"""Import Imp.fbx (with embedded AnimStack animations) into /Game/Quaternius/Monsters."""

from pathlib import Path
import unreal

ROOT = Path(__file__).resolve().parents[1]
imp_fbx = ROOT / "downloads" / "Quaternius" / "Bestiary_Monsters" / "Bestiary - Dungeon Monsters Kit[Standard]" / "Exports" / "FBX (Unity)" / "Imp.fbx"
assert imp_fbx.is_file(), imp_fbx

dest = "/Game/Quaternius/Monsters"

# 先尝试保留已有贴图/材质的同时，导入 FBX 的 SkeletalMesh + 全量 AnimSequence
options = unreal.FbxImportUI()
options.set_editor_property("import_mesh", True)
options.set_editor_property("import_as_skeletal", True)
options.set_editor_property("import_animations", True)
options.set_editor_property("import_materials", False)
options.set_editor_property("import_textures", False)
options.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_SKELETAL_MESH)
options.skeletal_mesh_import_data.set_editor_property("import_morph_targets", True)
options.skeletal_mesh_import_data.set_editor_property("convert_scene", True)
options.skeletal_mesh_import_data.set_editor_property("force_front_x_axis", False)
options.anim_sequence_import_data.set_editor_property("import_meshes_in_bone_hierarchy", False)
options.anim_sequence_import_data.set_editor_property("convert_scene", True)

# 注意：若已有 /Game/Quaternius/Monsters/Imp_Skeleton，先关联或统一使用 FBX 导入的新骨骼，防止骨架不匹配
skel_asset = unreal.load_asset(f"{dest}/Imp_Skeleton")
if skel_asset:
    options.set_editor_property("skeleton", skel_asset)

task = unreal.AssetImportTask()
task.set_editor_property("filename", str(imp_fbx))
task.set_editor_property("destination_path", dest)
task.set_editor_property("destination_name", "Imp_FBX")
task.set_editor_property("automated", True)
task.set_editor_property("save", True)
task.set_editor_property("replace_existing", True)
task.set_editor_property("options", options)

unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
paths = [str(p) for p in task.get_editor_property("imported_object_paths")]
unreal.log(f"Q_IMP_FBX_PATHS: {paths}")

# 扫描导入目录下所有 AnimSequence 与 SkeletalMesh
reg = unreal.AssetRegistryHelpers.get_asset_registry()
assets = reg.get_assets_by_path(dest, recursive=True)
for a in assets:
    cls = str(a.asset_class_path.asset_name)
    obj = a.get_asset()
    if cls == "AnimSequence":
        length = obj.get_play_length()
        frames = obj.get_number_of_sampled_keys() if hasattr(obj, "get_number_of_sampled_keys") else -1
        skel = obj.get_editor_property("skeleton")
        unreal.log(f"IMP_ANIM: {a.package_name} len={length:.3f}s keys={frames} skel={skel.get_name() if skel else None}")
    elif cls == "SkeletalMesh":
        b = obj.get_bounds()
        unreal.log(f"IMP_SK: {a.package_name} origin={b.origin} extent={b.box_extent}")

unreal.EditorAssetLibrary.save_directory(dest, only_if_is_dirty=False, recursive=True)
