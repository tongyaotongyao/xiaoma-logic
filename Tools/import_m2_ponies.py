"""覆盖导入模块 2 高平滑度细分曲面六色小马 GLB 到 /Game/Ponies 并输出网格校验指标。"""

from pathlib import Path
import unreal

ROOT = Path(__file__).resolve().parents[1]
SRC_DIR = ROOT / "Content" / "ImportSource" / "Ponies"
NAMES = ("Blue", "Brown", "Pink", "Red", "Yellow", "Mint")


def import_ponies():
    tasks = []
    for name in NAMES:
        glb = SRC_DIR / f"Pony_{name}.glb"
        if not glb.exists():
            print(f"[M2-UE] MISSING: {glb}")
            continue
        task = unreal.AssetImportTask()
        task.filename = str(glb)
        task.destination_path = "/Game/Ponies"
        task.destination_name = f"Pony_{name}"
        task.replace_existing = True
        task.automated = True
        task.save = True
        tasks.append(task)

    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)

    for name in NAMES:
        path = f"/Game/Ponies/Pony_{name}"
        mesh = unreal.EditorAssetLibrary.load_asset(path)
        if not mesh:
            print(f"[M2-UE] ERROR failed to load {path}")
            continue
        bounds = mesh.get_bounds()
        ext = bounds.box_extent
        tris = mesh.get_num_triangles(0) if hasattr(mesh, "get_num_triangles") else -1
        unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)
        print(f"[M2-UE] {path}: tris={tris}, extent=({ext.x:.1f}, {ext.y:.1f}, {ext.z:.1f}), mats={len(mesh.static_materials)}")


if __name__ == "__main__":
    import_ponies()
    print("[M2-UE] Done.")
