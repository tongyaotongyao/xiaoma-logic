"""批量导入 Quaternius 风格化自然、道具与怪物资产到 /Game/Quaternius/ 并打印包围盒尺寸。"""

from pathlib import Path
import unreal


ROOT = Path(__file__).resolve().parents[1]
DL = ROOT / "downloads" / "Quaternius"
NATURE_GLTF = DL / "Stylized_Nature_MegaKit" / "glTF"
PROPS_GLTF = DL / "Fantasy_Props_MegaKit" / "Exports" / "glTF"
MONSTER_GLB = DL / "Bestiary_Monsters" / "Bestiary - Dungeon Monsters Kit[Standard]" / "Exports" / "glTF"

NATURE_FILES = [
    "CommonTree_1.gltf",
    "CommonTree_2.gltf",
    "CommonTree_3.gltf",
    "Pine_1.gltf",
    "Pine_2.gltf",
    "Bush_Common.gltf",
    "Bush_Common_Flowers.gltf",
    "Flower_3_Group.gltf",
    "Flower_4_Group.gltf",
    "Grass_Common_Short.gltf",
    "Grass_Wispy_Short.gltf",
    "Fern_1.gltf",
    "Mushroom_Common.gltf",
    "Rock_Medium_1.gltf",
    "Rock_Medium_2.gltf",
    "Rock_Medium_3.gltf",
    "Pebble_Round_1.gltf",
    "Pebble_Round_2.gltf",
    "RockPath_Round_Small_1.gltf",
    "RockPath_Square_Small_1.gltf",
    "Clover_1.gltf",
]

PROPS_FILES = [
    "Chest_Wood.gltf",
    "Crate_Wooden.gltf",
    "Anvil_Log.gltf",
    "BookStand.gltf",
    "Carrot.gltf",
]


def import_batch(files, src_dir, dest_path):
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    tasks = []
    for name in files:
        filepath = src_dir / name
        if not filepath.is_file():
            unreal.log_warning(f"Q_IMPORT missing: {filepath}")
            continue
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", str(filepath))
        task.set_editor_property("destination_path", dest_path)
        task.set_editor_property("automated", True)
        task.set_editor_property("save", True)
        task.set_editor_property("replace_existing", True)
        tasks.append(task)
    if tasks:
        tools.import_asset_tasks(tasks)
    for task in tasks:
        paths = [str(p) for p in task.get_editor_property("imported_object_paths")]
        unreal.log(f"Q_IMPORT: {Path(task.filename).name} -> {paths}")
        for p in paths:
            asset = unreal.EditorAssetLibrary.load_asset(p)
            if isinstance(asset, unreal.StaticMesh):
                bounds = asset.get_bounding_box()
                size = bounds.max - bounds.min
                unreal.log(
                    f"Q_BOUNDS: {p} size=({size.x:.1f}, {size.y:.1f}, {size.z:.1f}) "
                    f"min=({bounds.min.x:.1f}, {bounds.min.y:.1f}, {bounds.min.z:.1f}) "
                    f"max=({bounds.max.x:.1f}, {bounds.max.y:.1f}, {bounds.max.z:.1f})"
                )


import_batch(NATURE_FILES, NATURE_GLTF, "/Game/Quaternius/Nature")
import_batch(PROPS_FILES, PROPS_GLTF, "/Game/Quaternius/Props")
if MONSTER_GLB.is_dir():
    import_batch(["Imp.glb"], MONSTER_GLB, "/Game/Quaternius/Monsters")

unreal.EditorAssetLibrary.save_directory("/Game/Quaternius", only_if_is_dirty=False, recursive=True)
unreal.log("Q_IMPORT: all done")
