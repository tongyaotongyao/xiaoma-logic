"""导入模块 1 的风格化障碍物与立体四叶草 FBX，并生成半透明浅金提示线与径向渐变道具底光圈材质。"""

from pathlib import Path
import unreal

ROOT = Path(__file__).resolve().parents[1]
PROP_SRC = ROOT / "ImportSource" / "Props"


def import_fbx(fbx_path: Path, dest_path: str, asset_name: str):
    task = unreal.AssetImportTask()
    task.filename = str(fbx_path)
    task.destination_path = dest_path
    task.destination_name = asset_name
    task.replace_existing = True
    task.automated = True
    task.save = True

    opts = unreal.FbxImportUI()
    opts.import_mesh = True
    opts.import_textures = False
    opts.import_materials = True
    opts.import_as_skeletal = False
    opts.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
    opts.static_mesh_import_data.combine_meshes = True
    opts.static_mesh_import_data.auto_generate_collision = True
    opts.static_mesh_import_data.normal_import_method = unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS
    task.options = opts

    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    full_path = f"{dest_path}/{asset_name}"
    mesh = unreal.EditorAssetLibrary.load_asset(full_path)
    if mesh:
        bounds = mesh.get_bounds()
        ext = bounds.box_extent
        unreal.EditorAssetLibrary.save_asset(full_path, only_if_is_dirty=False)
        print(f"[M1-UE] Imported {full_path}: extent=({ext.x:.1f}, {ext.y:.1f}, {ext.z:.1f}), mats={len(mesh.static_materials)}")
    else:
        print(f"[M1-UE] ERROR failed to import {full_path}")


def create_soft_hint_line_material():
    pkg = "/Game/Materials"
    name = "M_XiaomaSoftHintLine"
    full = f"{pkg}/{name}"
    if unreal.EditorAssetLibrary.does_asset_exist(full):
        unreal.EditorAssetLibrary.delete_asset(full)
    factory = unreal.MaterialFactoryNew()
    mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, pkg, unreal.Material, factory)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)

    mel = unreal.MaterialEditingLibrary
    col = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -320, -100)
    col.set_editor_property("parameter_name", "Color")
    col.set_editor_property("default_value", unreal.LinearColor(0.96, 0.84, 0.48, 1.0))

    op = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -320, 120)
    op.set_editor_property("parameter_name", "Opacity")
    op.set_editor_property("default_value", 0.42)

    mel.connect_material_property(col, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.connect_material_property(op, "", unreal.MaterialProperty.MP_OPACITY)
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(full, only_if_is_dirty=False)
    print(f"[M1-UE] Created material {full}")


def create_pickup_glow_material():
    """柔和径向渐变半透明底光圈材质（支持 Color / Opacity 动态参数）"""
    pkg = "/Game/Materials"
    name = "M_XiaomaPickupGlow"
    full = f"{pkg}/{name}"
    if unreal.EditorAssetLibrary.does_asset_exist(full):
        unreal.EditorAssetLibrary.delete_asset(full)
    factory = unreal.MaterialFactoryNew()
    mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, pkg, unreal.Material, factory)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)

    mel = unreal.MaterialEditingLibrary
    # UV -> Distance from (0.5, 0.5) -> Soft ring + inner glow
    uv = mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -820, 80)
    center = mel.create_material_expression(mat, unreal.MaterialExpressionConstant2Vector, -820, 200)
    center.set_editor_property("r", 0.5)
    center.set_editor_property("g", 0.5)

    dist = mel.create_material_expression(mat, unreal.MaterialExpressionDistance, -620, 120)
    mel.connect_material_expressions(uv, "", dist, "A")
    mel.connect_material_expressions(center, "", dist, "B")

    # 1 - clamp(dist * 2.0, 0, 1) -> smooth radial falloff
    mul2 = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -460, 120)
    c2 = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -600, 240)
    c2.set_editor_property("r", 2.0)
    mel.connect_material_expressions(dist, "", mul2, "A")
    mel.connect_material_expressions(c2, "", mul2, "B")

    sat = mel.create_material_expression(mat, unreal.MaterialExpressionSaturate, -320, 120)
    mel.connect_material_expressions(mul2, "", sat, "")

    inv = mel.create_material_expression(mat, unreal.MaterialExpressionOneMinus, -200, 120)
    mel.connect_material_expressions(sat, "", inv, "")

    # 乘以 Opacity 参数
    op_param = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -320, 260)
    op_param.set_editor_property("parameter_name", "Opacity")
    op_param.set_editor_property("default_value", 0.55)

    op_mul = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -60, 180)
    mel.connect_material_expressions(inv, "", op_mul, "A")
    mel.connect_material_expressions(op_param, "", op_mul, "B")

    col = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -320, -100)
    col.set_editor_property("parameter_name", "Color")
    col.set_editor_property("default_value", unreal.LinearColor(1.0, 0.82, 0.35, 1.0))

    mel.connect_material_property(col, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.connect_material_property(op_mul, "", unreal.MaterialProperty.MP_OPACITY)
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(full, only_if_is_dirty=False)
    print(f"[M1-UE] Created material {full}")


if __name__ == "__main__":
    for stem in ("ObsHayBale", "ObsWoodStump", "ObsMossRock", "Clover3D"):
        import_fbx(PROP_SRC / f"{stem}.fbx", "/Game/Props", stem)
    create_soft_hint_line_material()
    create_pickup_glow_material()
    print("[M1-UE] Done.")
