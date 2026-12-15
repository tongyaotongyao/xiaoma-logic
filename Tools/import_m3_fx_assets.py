"""导入模块 3 的风格化蝴蝶与花瓣 FBX，并创建双色渐变蝴蝶翅花纹材质（3 种）与花瓣/落叶材质（2 种）。"""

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
    opts.static_mesh_import_data.auto_generate_collision = False
    opts.static_mesh_import_data.normal_import_method = unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS
    task.options = opts

    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    full_path = f"{dest_path}/{asset_name}"
    mesh = unreal.EditorAssetLibrary.load_asset(full_path)
    if mesh:
        bounds = mesh.get_bounds()
        ext = bounds.box_extent
        unreal.EditorAssetLibrary.save_asset(full_path, only_if_is_dirty=False)
        print(f"[M3-UE] Imported {full_path}: extent=({ext.x:.1f}, {ext.y:.1f}, {ext.z:.1f})")
    else:
        print(f"[M3-UE] ERROR failed to import {full_path}")


def create_gradient_master(mat_name: str, default_inner, default_edge, emissive_boost: float, roughness: float):
    pkg = "/Game/Materials"
    full = f"{pkg}/{mat_name}"
    if unreal.EditorAssetLibrary.does_asset_exist(full):
        unreal.EditorAssetLibrary.delete_asset(full)

    factory = unreal.MaterialFactoryNew()
    mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(mat_name, pkg, unreal.Material, factory)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("used_with_instanced_static_meshes", True)

    mel = unreal.MaterialEditingLibrary
    uv = mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -640, 120)
    mask_u = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -460, 120)
    mask_u.set_editor_property("r", True)
    mask_u.set_editor_property("g", False)
    mask_u.set_editor_property("b", False)
    mask_u.set_editor_property("a", False)
    mel.connect_material_expressions(uv, "", mask_u, "")

    inner = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -460, -160)
    inner.set_editor_property("parameter_name", "InnerColor")
    inner.set_editor_property("default_value", unreal.LinearColor(*default_inner))

    edge = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -460, -20)
    edge.set_editor_property("parameter_name", "EdgeColor")
    edge.set_editor_property("default_value", unreal.LinearColor(*default_edge))

    lerp = mel.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, -220, -40)
    mel.connect_material_expressions(inner, "", lerp, "A")
    mel.connect_material_expressions(edge, "", lerp, "B")
    mel.connect_material_expressions(mask_u, "", lerp, "Alpha")

    em_const = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -220, 140)
    em_const.set_editor_property("r", emissive_boost)
    em_mul = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -60, 80)
    mel.connect_material_expressions(lerp, "", em_mul, "A")
    mel.connect_material_expressions(em_const, "", em_mul, "B")

    rough = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -60, 220)
    rough.set_editor_property("r", roughness)

    mel.connect_material_property(lerp, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(em_mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)

    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(full, only_if_is_dirty=False)
    print(f"[M3-UE] Created master material {full}")
    return mat


def create_mi(mi_name: str, parent_mat, inner_rgba, edge_rgba):
    pkg = "/Game/Materials"
    full = f"{pkg}/{mi_name}"
    if unreal.EditorAssetLibrary.does_asset_exist(full):
        unreal.EditorAssetLibrary.delete_asset(full)
    factory = unreal.MaterialInstanceConstantFactoryNew()
    mi = unreal.AssetToolsHelpers.get_asset_tools().create_asset(mi_name, pkg, unreal.MaterialInstanceConstant, factory)
    mel = unreal.MaterialEditingLibrary
    mel.set_material_instance_parent(mi, parent_mat)
    mel.set_material_instance_vector_parameter_value(mi, "InnerColor", unreal.LinearColor(*inner_rgba))
    mel.set_material_instance_vector_parameter_value(mi, "EdgeColor", unreal.LinearColor(*edge_rgba))
    unreal.EditorAssetLibrary.save_asset(full, only_if_is_dirty=False)
    print(f"[M3-UE] Created MI {full}")


if __name__ == "__main__":
    for stem in ("ButterflyWingL", "ButterflyBody", "Petal3D"):
        import_fbx(PROP_SRC / f"{stem}.fbx", "/Game/Props", stem)

    wing_master = create_gradient_master("M_XiaomaWingPattern", (1.0, 0.92, 0.48, 1.0), (0.86, 0.56, 0.14, 1.0), 0.22, 0.45)
    create_mi("MI_Butterfly_Yellow", wing_master, (1.00, 0.94, 0.54, 1.0), (0.90, 0.58, 0.14, 1.0))
    create_mi("MI_Butterfly_SkyBlue", wing_master, (0.76, 0.94, 1.00, 1.0), (0.30, 0.66, 0.98, 1.0))
    create_mi("MI_Butterfly_PinkWhite", wing_master, (1.00, 0.97, 0.98, 1.0), (0.98, 0.64, 0.78, 1.0))

    petal_master = create_gradient_master("M_XiaomaFallingPetal", (0.99, 0.72, 0.82, 1.0), (1.00, 0.94, 0.96, 1.0), 0.18, 0.52)
    create_mi("MI_Falling_SpringPetal", petal_master, (0.99, 0.72, 0.82, 1.0), (1.00, 0.95, 0.97, 1.0))
    create_mi("MI_Falling_AutumnLeaf", petal_master, (0.92, 0.50, 0.14, 1.0), (0.99, 0.80, 0.24, 1.0))

    print("[M3-UE] Done.")
