"""
导入 Quaternius Medieval Village MegaKit 中用于拼装牧场农舍、木栅栏与手推车的 FBX 与贴图，
并输出每个静态网格的精确包围盒到 Previews/village_bounds.txt。
"""

import os
import unreal

ROOT = r"D:\Agent-workspace\xiaoma-logic\downloads\Quaternius\Medieval_Village"
EAL = unreal.EditorAssetLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()

DEST_TEX = "/Game/MedievalVillage/Textures"
DEST_MESH = "/Game/MedievalVillage"

# 查找所需 FBX
NEEDED_FBX = [
    "Wall_Arch.fbx",
    "Wall_Plaster_WoodGrid.fbx",
    "Wall_Plaster_Straight.fbx",
    "Wall_Plaster_Window_Wide_Flat.fbx",
    "Wall_Plaster_Door_Round.fbx",
    "Window_Wide_Flat1.fbx",
    "WindowShutters_Wide_Flat_Open.fbx",
    "Window_Roof_Wide.fbx",
    "Roof_RoundTiles_6x6.fbx",
    "Roof_RoundTiles_6x8.fbx",
    "Roof_RoundTiles_4x6.fbx",
    "Roof_Dormer_RoundTile.fbx",
    "Roof_Front_Brick6.fbx",
    "Roof_Front_Brick4.fbx",
    "Floor_Brick.fbx",
    "Floor_WoodDark.fbx",
    "Corner_Exterior_Wood.fbx",
    "Prop_Chimney.fbx",
    "Prop_Chimney2.fbx",
    "Prop_Wagon.fbx",
    "Prop_WoodenFence_Single.fbx",
    "Prop_WoodenFence_Extension1.fbx",
    "Prop_WoodenFence_Extension2.fbx",
]


def find_fbx_map():
    found = {}
    for dirpath, _, filenames in os.walk(ROOT):
        # 优先选择 FBX 文件夹内的，跳过 gltf/obj
        if "FBX" not in dirpath and "fbx" not in dirpath:
            continue
        for fn in filenames:
            if fn in NEEDED_FBX and fn not in found:
                found[fn] = os.path.join(dirpath, fn)
    # 兜底全目录搜索
    if len(found) < len(NEEDED_FBX):
        for dirpath, _, filenames in os.walk(ROOT):
            for fn in filenames:
                if fn in NEEDED_FBX and fn not in found:
                    found[fn] = os.path.join(dirpath, fn)
    return found


def import_meshes():
    fbx_map = find_fbx_map()
    tasks = []
    for fn, full_path in sorted(fbx_map.items()):
        name = os.path.splitext(fn)[0]
        asset_path = f"{DEST_MESH}/{name}"
        if EAL.does_asset_exist(asset_path):
            continue
        opts = unreal.FbxImportUI()
        opts.import_mesh = True
        opts.import_textures = True
        opts.import_materials = True
        opts.import_as_skeletal = False
        opts.static_mesh_import_data.combine_meshes = True
        opts.static_mesh_import_data.auto_generate_collision = False
        opts.static_mesh_import_data.import_uniform_scale = 100.0

        t = unreal.AssetImportTask()
        t.filename = full_path
        t.destination_path = DEST_MESH
        t.destination_name = name
        t.automated = True
        t.save = True
        t.replace_existing = True
        t.options = opts
        tasks.append(t)

    if tasks:
        AT.import_asset_tasks(tasks)

    lines = []
    for fn in NEEDED_FBX:
        name = os.path.splitext(fn)[0]
        sm = unreal.load_asset(f"{DEST_MESH}/{name}")
        if isinstance(sm, unreal.StaticMesh):
            b = sm.get_bounding_box()
            sz = b.max - b.min
            lines.append(
                f"{name} | size=({sz.x:.1f},{sz.y:.1f},{sz.z:.1f}) | min=({b.min.x:.1f},{b.min.y:.1f},{b.min.z:.1f}) | max=({b.max.x:.1f},{b.max.y:.1f},{b.max.z:.1f})"
            )
            # 打印材质槽名便于后续统一风格化材质
            slots = [str(s.material_slot_name) for s in sm.static_materials]
            lines.append(f"  slots: {', '.join(slots)}")
        else:
            lines.append(f"{name} | MISSING")

    out_path = r"D:\Agent-workspace\xiaoma-logic\Previews\village_bounds.txt"
    with open(out_path, "w", encoding="utf-8") as f:
        f.write("\n".join(lines))
    unreal.log(f"Wrote {len(lines)} lines to {out_path}")


if __name__ == "__main__":
    import_meshes()
