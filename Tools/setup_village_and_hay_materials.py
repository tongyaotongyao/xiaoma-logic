"""
1. 导入 downloads/Generated/HayBale.obj 到 /Game/FarmVillage/HayBale
2. 导入 Medieval_Village 贴图并创建风格化父材质 M_VillageStylized（柔和低高光、无噪点法线、暖色提亮）
3. 为 MedievalVillage 建筑与 HayBale 分配风格化材质实例，彻底统一画风
"""

import os
import unreal

EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()

TEX_SRC_DIR = r"D:\Agent-workspace\xiaoma-logic\downloads\Quaternius\Medieval_Village\Medieval Village MegaKit[Standard]\Textures"
TEX_DEST = "/Game/MedievalVillage/Textures"


def import_haybale():
    obj_path = r"D:\Agent-workspace\xiaoma-logic\downloads\Generated\HayBale.obj"
    if not os.path.exists(obj_path):
        unreal.log_error(f"Missing {obj_path}")
        return
    opts = unreal.FbxImportUI()
    opts.import_mesh = True
    opts.import_textures = False
    opts.import_materials = False
    opts.import_as_skeletal = False
    opts.static_mesh_import_data.combine_meshes = False
    opts.static_mesh_import_data.auto_generate_collision = False
    opts.static_mesh_import_data.import_uniform_scale = 100.0

    t = unreal.AssetImportTask()
    t.filename = obj_path
    t.destination_path = "/Game/FarmVillage"
    t.destination_name = "HayBale"
    t.automated = True
    t.save = True
    t.replace_existing = True
    t.options = opts
    AT.import_asset_tasks([t])


def import_village_textures():
    needed = [
        "T_Plaster_BaseColor.png",
        "T_RoundTiles_BaseColor.png",
        "T_WoodTrim_BaseColor.png",
        "T_Brick_BaseColor.png",
        "T_RockTrim_BaseColor.png",
        "T_UnevenBrick_BaseColor.png",
    ]
    tasks = []
    for fn in needed:
        name = os.path.splitext(fn)[0]
        if EAL.does_asset_exist(f"{TEX_DEST}/{name}"):
            continue
        full = os.path.join(TEX_SRC_DIR, fn)
        if not os.path.exists(full):
            unreal.log_warning(f"Missing texture {full}")
            continue
        t = unreal.AssetImportTask()
        t.filename = full
        t.destination_path = TEX_DEST
        t.destination_name = name
        t.automated = True
        t.save = True
        t.replace_existing = True
        tasks.append(t)
    if tasks:
        AT.import_asset_tasks(tasks)


def create_village_stylized_master():
    mat_path = "/Game/Materials/M_VillageStylized"
    if EAL.does_asset_exist(mat_path):
        EAL.delete_asset(mat_path)
    mat = AT.create_asset("M_VillageStylized", "/Game/Materials", unreal.Material, unreal.MaterialFactoryNew())

    tex = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -760, -220)
    tex.set_editor_property("parameter_name", "BaseColorTexture")
    default_tex = unreal.load_asset(f"{TEX_DEST}/T_Plaster_BaseColor")
    if default_tex:
        tex.set_editor_property("texture", default_tex)

    tint = MEL.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -760, 20)
    tint.set_editor_property("parameter_name", "Tint")
    tint.set_editor_property("default_value", unreal.LinearColor(1.0, 1.0, 1.0, 1.0))

    mul = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -480, -120)
    MEL.connect_material_expressions(tex, "RGB", mul, "A")
    MEL.connect_material_expressions(tint, "", mul, "B")

    # 轻微暖色环境抬升防止阴影死黑
    glow_s = MEL.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -480, 100)
    glow_s.set_editor_property("parameter_name", "EmissiveBoost")
    glow_s.set_editor_property("default_value", 0.06)
    glow = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -280, 40)
    MEL.connect_material_expressions(mul, "", glow, "A")
    MEL.connect_material_expressions(glow_s, "", glow, "B")

    rough = MEL.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -280, 180)
    rough.set_editor_property("parameter_name", "Roughness")
    rough.set_editor_property("default_value", 0.84)

    spec = MEL.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -280, 260)
    spec.set_editor_property("parameter_name", "Specular")
    spec.set_editor_property("default_value", 0.10)

    MEL.connect_material_property(mul, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(glow, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)
    MEL.recompile_material(mat)
    EAL.save_loaded_asset(mat)
    return mat


def make_mi(name, parent, tex_name=None, tint=(1.0, 1.0, 1.0), emissive=0.06, rough=0.84):
    path = f"/Game/Materials/{name}"
    if EAL.does_asset_exist(path):
        mi = unreal.load_asset(path)
    else:
        mi = AT.create_asset(name, "/Game/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property("parent", parent)
    if tex_name:
        tex = unreal.load_asset(f"{TEX_DEST}/{tex_name}")
        if tex:
            MEL.set_material_instance_texture_parameter_value(mi, "BaseColorTexture", tex)
    MEL.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(tint[0], tint[1], tint[2], 1.0))
    MEL.set_material_instance_scalar_parameter_value(mi, "EmissiveBoost", emissive)
    MEL.set_material_instance_scalar_parameter_value(mi, "Roughness", rough)
    EAL.save_loaded_asset(mi)
    return mi


def main():
    import_haybale()
    import_village_textures()

    m_village = create_village_stylized_master()
    m_stylized = unreal.load_asset("/Game/Materials/M_XiaomaStylized")

    # 校准各材质槽的柔和童话配色（对照参考图：奶油墙、暖褐木梁、橘红瓦片、暖灰石烟囱、暖金窗光）
    slot_map = {
        "MI_Plaster": make_mi("MI_Village_Plaster", m_village, "T_Plaster_BaseColor", (1.06, 1.00, 0.90), 0.08, 0.86),
        "MI_WoodTrim": make_mi("MI_Village_Wood", m_village, "T_WoodTrim_BaseColor", (0.95, 0.78, 0.62), 0.05, 0.80),
        "MI_WoodTrim_Wear": make_mi("MI_Village_WoodWear", m_village, "T_WoodTrim_BaseColor", (0.90, 0.74, 0.58), 0.05, 0.82),
        "MI_RoundTiles": make_mi("MI_Village_Tiles", m_village, "T_RoundTiles_BaseColor", (1.18, 0.76, 0.58), 0.07, 0.80),
        "MI_Brick": make_mi("MI_Village_Brick", m_village, "T_Brick_BaseColor", (0.98, 0.90, 0.82), 0.06, 0.85),
        "MI_RockTrim": make_mi("MI_Village_Rock", m_village, "T_RockTrim_BaseColor", (0.92, 0.89, 0.85), 0.06, 0.86),
        "MI_UnevenBrick": make_mi("MI_Village_Chimney", m_village, "T_UnevenBrick_BaseColor", (0.95, 0.90, 0.86), 0.06, 0.86),
    }

    if m_stylized:
        mi_glass = make_mi("MI_Village_WindowGlow", m_stylized, None, (0.98, 0.84, 0.50), 0.25, 0.35)
        # M_XiaomaStylized 参数名是 Color / RoughnessBase / SpecularBase / RimStrength
        MEL.set_material_instance_vector_parameter_value(mi_glass, "Color", unreal.LinearColor(0.95, 0.80, 0.45, 1.0))
        MEL.set_material_instance_scalar_parameter_value(mi_glass, "RoughnessBase", 0.35)
        MEL.set_material_instance_scalar_parameter_value(mi_glass, "RimStrength", 0.30)
        EAL.save_loaded_asset(mi_glass)
        slot_map["MI_WindowGlass"] = mi_glass

    # 应用到所有 /Game/MedievalVillage 静态网格
    for asset_path in EAL.list_assets("/Game/MedievalVillage", recursive=False):
        sm = unreal.load_asset(asset_path)
        if not isinstance(sm, unreal.StaticMesh):
            continue
        changed = False
        for idx, slot in enumerate(sm.static_materials):
            sname = str(slot.material_slot_name)
            if sname in slot_map:
                sm.set_material(idx, slot_map[sname])
                changed = True
        if changed:
            EAL.save_loaded_asset(sm)

    # 给 HayBale 分配暖金干草 & 绳索材质
    hay_sm = unreal.load_asset("/Game/FarmVillage/HayBale")
    if isinstance(hay_sm, unreal.StaticMesh) and m_stylized:
        mi_hay = AT.create_asset("MI_HayStraw", "/Game/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew()) if not EAL.does_asset_exist("/Game/Materials/MI_HayStraw") else unreal.load_asset("/Game/Materials/MI_HayStraw")
        mi_hay.set_editor_property("parent", m_stylized)
        MEL.set_material_instance_vector_parameter_value(mi_hay, "Color", unreal.LinearColor(0.76, 0.50, 0.10, 1.0))
        MEL.set_material_instance_scalar_parameter_value(mi_hay, "RoughnessBase", 0.90)
        MEL.set_material_instance_scalar_parameter_value(mi_hay, "SpecularBase", 0.08)
        MEL.set_material_instance_scalar_parameter_value(mi_hay, "RimStrength", 0.05)
        EAL.save_loaded_asset(mi_hay)

        mi_rope = AT.create_asset("MI_HayRope", "/Game/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew()) if not EAL.does_asset_exist("/Game/Materials/MI_HayRope") else unreal.load_asset("/Game/Materials/MI_HayRope")
        mi_rope.set_editor_property("parent", m_stylized)
        MEL.set_material_instance_vector_parameter_value(mi_rope, "Color", unreal.LinearColor(0.55, 0.36, 0.20, 1.0))
        MEL.set_material_instance_scalar_parameter_value(mi_rope, "RoughnessBase", 0.88)
        EAL.save_loaded_asset(mi_rope)

        if len(hay_sm.static_materials) >= 2:
            hay_sm.set_material(0, mi_hay)
            hay_sm.set_material(1, mi_rope)
            EAL.save_loaded_asset(hay_sm)

    unreal.log("Finished Village stylized materials and HayBale setup.")


if __name__ == "__main__":
    main()
