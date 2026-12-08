"""Import KayKit Ranger (Herdsman), Skeleton_Rogue (Patroller), and Rig_Medium animations into /Game/Characters."""

from pathlib import Path
import unreal

ROOT = Path(__file__).resolve().parents[1]
ADV_ROOT = ROOT / "downloads" / "KayKit" / "Adventurers" / "KayKit_Adventurers_2.0_FREE"
SKEL_ROOT = ROOT / "downloads" / "KayKit" / "Skeletons"

DEST_CHAR = "/Game/Characters"
DEST_ANIM = "/Game/Characters/Anims"

# 清理此前 Imp_FBX 的测试残留
if unreal.EditorAssetLibrary.does_asset_exist("/Game/Quaternius/Monsters/Imp_FBX"):
    unreal.EditorAssetLibrary.delete_asset("/Game/Quaternius/Monsters/Imp_FBX")

def import_glb(path: Path, dest: str, name: str = ""):
    assert path.is_file(), f"Missing file: {path}"
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", str(path))
    task.set_editor_property("destination_path", dest)
    if name:
        task.set_editor_property("destination_name", name)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", True)
    task.set_editor_property("replace_existing", True)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    paths = [str(p) for p in task.get_editor_property("imported_object_paths")]
    unreal.log(f"IMPORTED {path.name} -> {len(paths)} assets: {paths[:6]}")
    return paths

ranger_glb = next(ADV_ROOT.rglob("Ranger.glb"))
rogue_glb = SKEL_ROOT / "Skeleton_Rogue.glb"
anim_gen_glb = next(ADV_ROOT.rglob("Rig_Medium_General.glb"))
anim_mov_glb = next(ADV_ROOT.rglob("Rig_Medium_MovementBasic.glb"))

import_glb(ranger_glb, DEST_CHAR, "Ranger")
import_glb(rogue_glb, DEST_CHAR, "Skeleton_Rogue")
import_glb(anim_gen_glb, DEST_ANIM)
import_glb(anim_mov_glb, DEST_ANIM)

# 如果生成的动画绑定到了各自生成的 Skeleton，检查它们与 Ranger/Skeleton_Rogue 的 Skeleton 是否相同，
# 若不同则把 AnimSequence 的 skeleton 引用或用 Interchange 重导到同一 Skeleton。
reg = unreal.AssetRegistryHelpers.get_asset_registry()
all_assets = reg.get_assets_by_path(DEST_CHAR, recursive=True)

sk_map = {}
anims = []
for a in all_assets:
    cls = str(a.asset_class_path.asset_name)
    obj = a.get_asset()
    if cls == "SkeletalMesh":
        b = obj.get_bounds()
        sk = obj.get_editor_property("skeleton")
        sk_map[a.asset_name] = sk
        unreal.log(f"CHAR_SK: {a.package_name} skel={sk.get_path_name() if sk else None} origin={b.origin} extent={b.box_extent}")
    elif cls == "AnimSequence":
        length = obj.get_play_length()
        keys = obj.get_number_of_sampled_keys() if hasattr(obj, "get_number_of_sampled_keys") else -1
        sk = obj.get_editor_property("skeleton")
        anims.append((str(a.package_name), length, keys, sk.get_path_name() if sk else None))

unreal.log(f"TOTAL_ANIMS: {len(anims)}")
for pkg, l, k, sk in anims:
    unreal.log(f"CHAR_ANIM: {pkg} len={l:.3f}s keys={k} skel={sk}")

unreal.EditorAssetLibrary.save_directory(DEST_CHAR, only_if_is_dirty=False, recursive=True)
