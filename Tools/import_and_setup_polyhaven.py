"""
导入 Poly Haven CC0 高模资产与 2K PBR 贴图，并构建保留完整 BaseColor/Normal/Roughness/Alpha 的风格化 PBR 材质：
1. 导入 10 个 Poly Haven 高模到 /Game/PolyHaven/
2. 导入所有 PBR 贴图（含 Color Dilation 去白边后的 RGBA 叶片贴图、leafy_grass 地表贴图、thatch_roof_angled 稻草贴图）
3. 构建 M_PolyHavenFoliage / M_PolyHavenBark / M_PolyHavenPBR / 升级版 M_XiaomaGrass / 升级版 M_VillageStylized（接入 Normal+Roughness）
4. 输出所有新模型的包围盒与三角面数到 Previews/polyhaven_bounds.txt
"""

import os
import unreal

EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()

PH_ROOT = r"D:\Agent-workspace\xiaoma-logic\downloads\PolyHaven"
MV_TEX_DIR = r"D:\Agent-workspace\xiaoma-logic\downloads\Quaternius\Medieval_Village\Medieval Village MegaKit[Standard]\Textures"
DEST_MESH = "/Game/PolyHaven"
DEST_TEX = "/Game/PolyHaven/Textures"
DEST_MAT = "/Game/Materials"

MODELS = [
    "tree_small_02",
    "island_tree_01",
    "island_tree_02",
    "shrub_01",
    "shrub_02",
    "grass_medium_01",
    "grass_medium_02",
    "grass_bermuda_01",
    "fern_02",
    "Barrel_02",
    "barrel_03",
]


def import_meshes():
    tasks = []
    # 重新导入带 UV 的 HayBale
    hay_obj = r"D:\Agent-workspace\xiaoma-logic\downloads\Generated\HayBale.obj"
    if os.path.exists(hay_obj):
        opts = unreal.FbxImportUI()
        opts.import_mesh = True
        opts.import_textures = False
        opts.import_materials = False
        opts.import_as_skeletal = False
        opts.static_mesh_import_data.combine_meshes = False
        opts.static_mesh_import_data.auto_generate_collision = False
        opts.static_mesh_import_data.import_uniform_scale = 100.0
        t = unreal.AssetImportTask()
        t.filename = hay_obj
        t.destination_path = "/Game/FarmVillage"
        t.destination_name = "HayBale"
        t.automated = True
        t.save = True
        t.replace_existing = True
        t.options = opts
        tasks.append(t)

    for m in MODELS:
        fbx = os.path.join(PH_ROOT, m, f"{m}.fbx")
        if not os.path.exists(fbx):
            unreal.log_warning(f"Missing FBX: {fbx}")
            continue
        if EAL.does_asset_exist(f"{DEST_MESH}/{m}"):
            continue
        opts = unreal.FbxImportUI()
        opts.import_mesh = True
        opts.import_textures = False
        opts.import_materials = False
        opts.import_as_skeletal = False
        opts.static_mesh_import_data.combine_meshes = True
        opts.static_mesh_import_data.auto_generate_collision = False
        opts.static_mesh_import_data.import_uniform_scale = 100.0

        t = unreal.AssetImportTask()
        t.filename = fbx
        t.destination_path = DEST_MESH
        t.destination_name = m
        t.automated = True
        t.save = True
        t.replace_existing = True
        t.options = opts
        tasks.append(t)

    if tasks:
        AT.import_asset_tasks(tasks)


def import_textures():
    tasks = []
    for dirpath, _, filenames in os.walk(PH_ROOT):
        for fn in filenames:
            if not fn.lower().endswith((".png", ".jpg")):
                continue
            # 跳过已被合成为 _rgba.png 的独立 Alpha/Diff（保留 _nor_dx, _Rough, _Metal, _AO, _rgba）
            base = os.path.splitext(fn)[0]
            if base.endswith(("_Alpha", "_leaves_alpha")):
                continue
            dest = DEST_TEX
            if EAL.does_asset_exist(f"{dest}/{base}"):
                continue
            t = unreal.AssetImportTask()
            t.filename = os.path.join(dirpath, fn)
            t.destination_path = dest
            t.destination_name = base
            t.automated = True
            t.save = True
            t.replace_existing = True
            tasks.append(t)

    # 导入 Medieval_Village 的 Normal & Roughness 贴图
    mv_extra = [
        "T_Plaster_Normal.png",
        "T_RoundTiles_Normal.png",
        "T_RoundTiles_Roughness.png",
        "T_WoodTrim_Normal.png",
        "T_WoodTrim_Roughness.png",
        "T_Brick_Normal.png",
        "T_Brick_Roughness.png",
        "T_RockTrim_Normal.png",
        "T_UnevenBrick_Normal.png",
        "T_UnevenBrick_Roughness.png",
    ]
    for fn in mv_extra:
        full = os.path.join(MV_TEX_DIR, fn)
        base = os.path.splitext(fn)[0]
        if os.path.exists(full) and not EAL.does_asset_exist(f"/Game/MedievalVillage/Textures/{base}"):
            t = unreal.AssetImportTask()
            t.filename = full
            t.destination_path = "/Game/MedievalVillage/Textures"
            t.destination_name = base
            t.automated = True
            t.save = True
            t.replace_existing = True
            tasks.append(t)

    if tasks:
        AT.import_asset_tasks(tasks)

    # 确保法线贴图压缩模式为 TC_Normalmap，Roughness/Metal/AO 关闭 sRGB
    for pkg_dir in (DEST_TEX, "/Game/MedievalVillage/Textures"):
        for ap in EAL.list_assets(pkg_dir, recursive=False):
            tex = unreal.load_asset(ap)
            if not isinstance(tex, unreal.Texture2D):
                continue
            name = ap.split("/")[-1].lower()
            changed = False
            if "nor_dx" in name or "_normal" in name:
                if tex.compression_settings != unreal.TextureCompressionSettings.TC_NORMALMAP:
                    tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
                    tex.set_editor_property("srgb", False)
                    changed = True
            elif any(k in name for k in ("_rough", "_metal", "_ao", "_orm")):
                if tex.srgb:
                    tex.set_editor_property("srgb", False)
                    changed = True
            if changed:
                EAL.save_loaded_asset(tex)


def recreate_mat(name: str):
    full = f"{DEST_MAT}/{name}"
    if EAL.does_asset_exist(full):
        EAL.delete_asset(full)
    return AT.create_asset(name, DEST_MAT, unreal.Material, unreal.MaterialFactoryNew())


def build_pbr_master_materials():
    # 1) M_PolyHavenFoliage: Masked TwoSidedFoliage + Color-Dilated RGBA + Normal + Roughness + Warm Stylized Tint
    mf = recreate_mat("M_PolyHavenFoliage")
    mf.set_editor_property("used_with_instanced_static_meshes", True)
    mf.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    mf.set_editor_property("opacity_mask_clip_value", 0.56)
    mf.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    mf.set_editor_property("two_sided", True)

    t_col = MEL.create_material_expression(mf, unreal.MaterialExpressionTextureSampleParameter2D, -780, -260)
    t_col.set_editor_property("parameter_name", "BaseColorRGBA")
    def_f_col = unreal.load_asset(f"{DEST_TEX}/grass_medium_02_rgba")
    if def_f_col:
        t_col.set_editor_property("texture", def_f_col)
    tint = MEL.create_material_expression(mf, unreal.MaterialExpressionVectorParameter, -780, -40)
    tint.set_editor_property("parameter_name", "Tint")
    tint.set_editor_property("default_value", unreal.LinearColor(1.05, 1.25, 0.80, 1.0))

    mul_c = MEL.create_material_expression(mf, unreal.MaterialExpressionMultiply, -480, -180)
    MEL.connect_material_expressions(t_col, "RGB", mul_c, "A")
    MEL.connect_material_expressions(tint, "", mul_c, "B")

    # 次表面透光（柔化树叶与草簇暗部）
    sss_s = MEL.create_material_expression(mf, unreal.MaterialExpressionConstant, -480, 40)
    sss_s.set_editor_property("r", 0.58)
    sss_col = MEL.create_material_expression(mf, unreal.MaterialExpressionMultiply, -280, 0)
    MEL.connect_material_expressions(mul_c, "", sss_col, "A")
    MEL.connect_material_expressions(sss_s, "", sss_col, "B")

    t_nor = MEL.create_material_expression(mf, unreal.MaterialExpressionTextureSampleParameter2D, -780, 180)
    t_nor.set_editor_property("parameter_name", "NormalMap")
    t_nor.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    def_f_nor = unreal.load_asset(f"{DEST_TEX}/grass_medium_02_nor_dx")
    if def_f_nor:
        t_nor.set_editor_property("texture", def_f_nor)

    t_rgh = MEL.create_material_expression(mf, unreal.MaterialExpressionTextureSampleParameter2D, -780, 380)
    t_rgh.set_editor_property("parameter_name", "RoughnessMap")
    t_rgh.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    def_f_rgh = unreal.load_asset(f"{DEST_TEX}/grass_medium_02_Rough")
    if def_f_rgh:
        t_rgh.set_editor_property("texture", def_f_rgh)

    spec = MEL.create_material_expression(mf, unreal.MaterialExpressionConstant, -320, 420)
    spec.set_editor_property("r", 0.14)

    MEL.connect_material_property(mul_c, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(t_col, "A", unreal.MaterialProperty.MP_OPACITY_MASK)
    MEL.connect_material_property(t_nor, "RGB", unreal.MaterialProperty.MP_NORMAL)
    MEL.connect_material_property(t_rgh, "R", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)
    MEL.connect_material_property(sss_col, "", unreal.MaterialProperty.MP_SUBSURFACE_COLOR)
    MEL.recompile_material(mf)
    EAL.save_loaded_asset(mf)

    # 2) M_PolyHavenPBR: 通用高模 PBR（树干/树枝/木桶/干草垛/水井）
    mp = recreate_mat("M_PolyHavenPBR")
    mp.set_editor_property("used_with_instanced_static_meshes", True)

    p_col = MEL.create_material_expression(mp, unreal.MaterialExpressionTextureSampleParameter2D, -780, -240)
    p_col.set_editor_property("parameter_name", "BaseColorMap")
    def_p_col = unreal.load_asset(f"{DEST_TEX}/Barrel_02_Diffuse")
    if def_p_col:
        p_col.set_editor_property("texture", def_p_col)
    p_tint = MEL.create_material_expression(mp, unreal.MaterialExpressionVectorParameter, -780, -20)
    p_tint.set_editor_property("parameter_name", "Tint")
    p_tint.set_editor_property("default_value", unreal.LinearColor(1.05, 1.02, 0.96, 1.0))

    p_mul = MEL.create_material_expression(mp, unreal.MaterialExpressionMultiply, -480, -140)
    MEL.connect_material_expressions(p_col, "RGB", p_mul, "A")
    MEL.connect_material_expressions(p_tint, "", p_mul, "B")

    p_glow_s = MEL.create_material_expression(mp, unreal.MaterialExpressionScalarParameter, -480, 40)
    p_glow_s.set_editor_property("parameter_name", "EmissiveBoost")
    p_glow_s.set_editor_property("default_value", 0.04)
    p_glow = MEL.create_material_expression(mp, unreal.MaterialExpressionMultiply, -280, 0)
    MEL.connect_material_expressions(p_mul, "", p_glow, "A")
    MEL.connect_material_expressions(p_glow_s, "", p_glow, "B")

    p_nor = MEL.create_material_expression(mp, unreal.MaterialExpressionTextureSampleParameter2D, -780, 180)
    p_nor.set_editor_property("parameter_name", "NormalMap")
    p_nor.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    def_p_nor = unreal.load_asset(f"{DEST_TEX}/Barrel_02_nor_dx")
    if def_p_nor:
        p_nor.set_editor_property("texture", def_p_nor)

    p_rgh = MEL.create_material_expression(mp, unreal.MaterialExpressionTextureSampleParameter2D, -780, 380)
    p_rgh.set_editor_property("parameter_name", "RoughnessMap")
    p_rgh.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    def_p_rgh = unreal.load_asset(f"{DEST_TEX}/Barrel_02_Rough")
    if def_p_rgh:
        p_rgh.set_editor_property("texture", def_p_rgh)

    p_met = MEL.create_material_expression(mp, unreal.MaterialExpressionScalarParameter, -320, 460)
    p_met.set_editor_property("parameter_name", "Metallic")
    p_met.set_editor_property("default_value", 0.0)

    MEL.connect_material_property(p_mul, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(p_glow, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.connect_material_property(p_nor, "RGB", unreal.MaterialProperty.MP_NORMAL)
    MEL.connect_material_property(p_rgh, "R", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(p_met, "", unreal.MaterialProperty.MP_METALLIC)
    MEL.recompile_material(mp)
    EAL.save_loaded_asset(mp)

    # 3) 升级 M_VillageStylized：加入 NormalMap 与 RoughnessMap（保留农舍、木栅栏、手推车精细纹理）
    mv = recreate_mat("M_VillageStylized")
    v_col = MEL.create_material_expression(mv, unreal.MaterialExpressionTextureSampleParameter2D, -780, -240)
    v_col.set_editor_property("parameter_name", "BaseColorTexture")
    def_v_col = unreal.load_asset("/Game/MedievalVillage/Textures/T_Plaster_BaseColor")
    if def_v_col:
        v_col.set_editor_property("texture", def_v_col)
    v_tint = MEL.create_material_expression(mv, unreal.MaterialExpressionVectorParameter, -780, -20)
    v_tint.set_editor_property("parameter_name", "Tint")
    v_tint.set_editor_property("default_value", unreal.LinearColor(1.0, 1.0, 1.0, 1.0))

    v_mul = MEL.create_material_expression(mv, unreal.MaterialExpressionMultiply, -480, -140)
    MEL.connect_material_expressions(v_col, "RGB", v_mul, "A")
    MEL.connect_material_expressions(v_tint, "", v_mul, "B")

    v_glow_s = MEL.create_material_expression(mv, unreal.MaterialExpressionScalarParameter, -480, 40)
    v_glow_s.set_editor_property("parameter_name", "EmissiveBoost")
    v_glow_s.set_editor_property("default_value", 0.04)
    v_glow = MEL.create_material_expression(mv, unreal.MaterialExpressionMultiply, -280, 0)
    MEL.connect_material_expressions(v_mul, "", v_glow, "A")
    MEL.connect_material_expressions(v_glow_s, "", v_glow, "B")

    v_nor = MEL.create_material_expression(mv, unreal.MaterialExpressionTextureSampleParameter2D, -780, 180)
    v_nor.set_editor_property("parameter_name", "NormalTexture")
    v_nor.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    def_v_nor = unreal.load_asset("/Game/MedievalVillage/Textures/T_Plaster_Normal")
    if def_v_nor:
        v_nor.set_editor_property("texture", def_v_nor)

    v_rgh = MEL.create_material_expression(mv, unreal.MaterialExpressionTextureSampleParameter2D, -780, 380)
    v_rgh.set_editor_property("parameter_name", "RoughnessTexture")
    v_rgh.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    def_v_rgh = unreal.load_asset("/Game/MedievalVillage/Textures/T_WoodTrim_Roughness")
    if def_v_rgh:
        v_rgh.set_editor_property("texture", def_v_rgh)

    v_spec = MEL.create_material_expression(mv, unreal.MaterialExpressionConstant, -320, 440)
    v_spec.set_editor_property("r", 0.16)

    MEL.connect_material_property(v_mul, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(v_glow, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.connect_material_property(v_nor, "RGB", unreal.MaterialProperty.MP_NORMAL)
    MEL.connect_material_property(v_rgh, "R", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(v_spec, "", unreal.MaterialProperty.MP_SPECULAR)
    MEL.recompile_material(mv)
    EAL.save_loaded_asset(mv)

    # 4) 升级 M_XiaomaGrass：接入 Poly Haven leafy_grass 2K PBR 贴图（平铺草叶纹理 + 法线 + 宏观色斑），消除纯绿板感
    mg = recreate_mat("M_XiaomaGrass")
    wp = MEL.create_material_expression(mg, unreal.MaterialExpressionWorldPosition, -1250, -180)
    uv_scale = MEL.create_material_expression(mg, unreal.MaterialExpressionConstant, -1250, -40)
    uv_scale.set_editor_property("r", 0.0028)
    wp_mask = MEL.create_material_expression(mg, unreal.MaterialExpressionComponentMask, -1060, -180)
    wp_mask.set_editor_property("r", True)
    wp_mask.set_editor_property("g", True)
    wp_mask.set_editor_property("b", False)
    MEL.connect_material_expressions(wp, "", wp_mask, "")

    uv_mul = MEL.create_material_expression(mg, unreal.MaterialExpressionMultiply, -900, -160)
    MEL.connect_material_expressions(wp_mask, "", uv_mul, "A")
    MEL.connect_material_expressions(uv_scale, "", uv_mul, "B")

    g_diff = MEL.create_material_expression(mg, unreal.MaterialExpressionTextureSample, -680, -240)
    g_tex = unreal.load_asset(f"{DEST_TEX}/leafy_grass_Diffuse")
    if g_tex:
        g_diff.set_editor_property("texture", g_tex)
    MEL.connect_material_expressions(uv_mul, "", g_diff, "UVs")

    # 鲜活翠绿草坪配色 + 世界空间宏观色斑变化（彻底消除苍白沙地感）
    g_tint_a = MEL.create_material_expression(mg, unreal.MaterialExpressionConstant3Vector, -860, -20)
    g_tint_a.set_editor_property("constant", unreal.LinearColor(0.38, 0.72, 0.22, 1.0))
    g_tint_b = MEL.create_material_expression(mg, unreal.MaterialExpressionConstant3Vector, -860, 80)
    g_tint_b.set_editor_property("constant", unreal.LinearColor(0.56, 0.86, 0.28, 1.0))

    g_noise = MEL.create_material_expression(mg, unreal.MaterialExpressionNoise, -1060, 40)
    g_noise.set_editor_property("scale", 0.0022)
    g_noise.set_editor_property("levels", 2)
    MEL.connect_material_expressions(wp, "", g_noise, "Position")

    g_lerp = MEL.create_material_expression(mg, unreal.MaterialExpressionLinearInterpolate, -640, 20)
    MEL.connect_material_expressions(g_tint_a, "", g_lerp, "A")
    MEL.connect_material_expressions(g_tint_b, "", g_lerp, "B")
    MEL.connect_material_expressions(g_noise, "", g_lerp, "Alpha")

    g_col = MEL.create_material_expression(mg, unreal.MaterialExpressionMultiply, -420, -160)
    MEL.connect_material_expressions(g_diff, "RGB", g_col, "A")
    MEL.connect_material_expressions(g_lerp, "", g_col, "B")

    g_nor = MEL.create_material_expression(mg, unreal.MaterialExpressionTextureSample, -680, 160)
    gn_tex = unreal.load_asset(f"{DEST_TEX}/leafy_grass_nor_dx")
    if gn_tex:
        g_nor.set_editor_property("texture", gn_tex)
        g_nor.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    MEL.connect_material_expressions(uv_mul, "", g_nor, "UVs")

    g_rgh = MEL.create_material_expression(mg, unreal.MaterialExpressionTextureSample, -680, 360)
    gr_tex = unreal.load_asset(f"{DEST_TEX}/leafy_grass_Rough")
    if gr_tex:
        g_rgh.set_editor_property("texture", gr_tex)
        g_rgh.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    MEL.connect_material_expressions(uv_mul, "", g_rgh, "UVs")

    g_spec = MEL.create_material_expression(mg, unreal.MaterialExpressionConstant, -320, 420)
    g_spec.set_editor_property("r", 0.08)

    MEL.connect_material_property(g_col, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(g_nor, "RGB", unreal.MaterialProperty.MP_NORMAL)
    MEL.connect_material_property(g_rgh, "R", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(g_spec, "", unreal.MaterialProperty.MP_SPECULAR)
    MEL.recompile_material(mg)
    EAL.save_loaded_asset(mg)

    return mf, mp, mv


def make_pbr_mi(name, parent, tex_map, vec_map=None, scalar_map=None):
    path = f"{DEST_MAT}/{name}"
    if EAL.does_asset_exist(path):
        mi = unreal.load_asset(path)
    else:
        mi = AT.create_asset(name, DEST_MAT, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property("parent", parent)
    for k, tex_path in tex_map.items():
        t = unreal.load_asset(tex_path)
        if t:
            MEL.set_material_instance_texture_parameter_value(mi, k, t)
    if vec_map:
        for k, rgba in vec_map.items():
            MEL.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(*rgba))
    if scalar_map:
        for k, val in scalar_map.items():
            MEL.set_material_instance_scalar_parameter_value(mi, k, float(val))
    EAL.save_loaded_asset(mi)
    return mi


def assign_materials_and_report(mf, mp, mv):
    # 为 Medieval_Village 更新带 Normal/Roughness 的 MI
    mv_slots = {
        "MI_Plaster": ("MI_Village_Plaster", "/Game/MedievalVillage/Textures/T_Plaster_BaseColor", "/Game/MedievalVillage/Textures/T_Plaster_Normal", None, (1.06, 1.00, 0.90, 1.0)),
        "MI_WoodTrim": ("MI_Village_Wood", "/Game/MedievalVillage/Textures/T_WoodTrim_BaseColor", "/Game/MedievalVillage/Textures/T_WoodTrim_Normal", "/Game/MedievalVillage/Textures/T_WoodTrim_Roughness", (0.95, 0.78, 0.62, 1.0)),
        "MI_WoodTrim_Wear": ("MI_Village_WoodWear", "/Game/MedievalVillage/Textures/T_WoodTrim_BaseColor", "/Game/MedievalVillage/Textures/T_WoodTrim_Normal", "/Game/MedievalVillage/Textures/T_WoodTrim_Roughness", (0.90, 0.74, 0.58, 1.0)),
        "MI_RoundTiles": ("MI_Village_Tiles", "/Game/MedievalVillage/Textures/T_RoundTiles_BaseColor", "/Game/MedievalVillage/Textures/T_RoundTiles_Normal", "/Game/MedievalVillage/Textures/T_RoundTiles_Roughness", (1.16, 0.76, 0.58, 1.0)),
        "MI_Brick": ("MI_Village_Brick", "/Game/MedievalVillage/Textures/T_Brick_BaseColor", "/Game/MedievalVillage/Textures/T_Brick_Normal", "/Game/MedievalVillage/Textures/T_Brick_Roughness", (0.98, 0.90, 0.82, 1.0)),
        "MI_RockTrim": ("MI_Village_Rock", "/Game/MedievalVillage/Textures/T_RockTrim_BaseColor", "/Game/MedievalVillage/Textures/T_RockTrim_Normal", None, (0.92, 0.89, 0.85, 1.0)),
        "MI_UnevenBrick": ("MI_Village_Chimney", "/Game/MedievalVillage/Textures/T_UnevenBrick_BaseColor", "/Game/MedievalVillage/Textures/T_UnevenBrick_Normal", "/Game/MedievalVillage/Textures/T_UnevenBrick_Roughness", (0.95, 0.90, 0.86, 1.0)),
    }
    for _, (mi_name, bc, nor, rgh, tint) in mv_slots.items():
        tmap = {"BaseColorTexture": bc}
        if nor:
            tmap["NormalTexture"] = nor
        if rgh:
            tmap["RoughnessTexture"] = rgh
        make_pbr_mi(mi_name, mv, tmap, {"Tint": tint}, {"EmissiveBoost": 0.04})

    # 为 HayBale 分配 2K thatch_roof_angled PBR 稻草材质
    hay_sm = unreal.load_asset("/Game/FarmVillage/HayBale")
    if isinstance(hay_sm, unreal.StaticMesh):
        mi_hay = make_pbr_mi(
            "MI_HayStraw_PBR",
            mp,
            {
                "BaseColorMap": f"{DEST_TEX}/thatch_roof_angled_Diffuse",
                "NormalMap": f"{DEST_TEX}/thatch_roof_angled_nor_dx",
                "RoughnessMap": f"{DEST_TEX}/thatch_roof_angled_Rough",
            },
            {"Tint": (1.28, 1.02, 0.42, 1.0)},
            {"EmissiveBoost": 0.04, "Metallic": 0.0},
        )
        hay_sm.set_material(0, mi_hay)
        EAL.save_loaded_asset(hay_sm)

    # 为 Well 分配真实石砖 & 瓦片 & 木纹 PBR 材质（替换旧纯色块）
    well_sm = unreal.load_asset("/Game/FarmVillage/Well")
    if isinstance(well_sm, unreal.StaticMesh):
        mi_stone = unreal.load_asset(f"{DEST_MAT}/MI_Village_Rock")
        mi_wood = unreal.load_asset(f"{DEST_MAT}/MI_Village_Wood")
        mi_tile = unreal.load_asset(f"{DEST_MAT}/MI_Village_Tiles")
        for idx, slot in enumerate(well_sm.static_materials):
            sn = str(slot.material_slot_name).lower()
            if "grey" in sn or "stone" in sn or "rock" in sn:
                if mi_stone:
                    well_sm.set_material(idx, mi_stone)
            elif "red" in sn or "roof" in sn:
                if mi_tile:
                    well_sm.set_material(idx, mi_tile)
            elif "brown" in sn or "wood" in sn:
                if mi_wood:
                    well_sm.set_material(idx, mi_wood)
        EAL.save_loaded_asset(well_sm)

    # 为 Poly Haven 树木、灌木、草簇、木桶分配完整 PBR 材质并输出尺寸/面数报告
    lines = []
    for m in MODELS:
        sm = unreal.load_asset(f"{DEST_MESH}/{m}")
        if not isinstance(sm, unreal.StaticMesh):
            lines.append(f"{m} | MISSING")
            continue

        # 识别各材质槽（树干/树枝/叶片/木桶）
        for idx, slot in enumerate(sm.static_materials):
            sn = str(slot.material_slot_name).lower()
            if "leaf" in sn or "leaves" in sn or m in ("shrub_01", "shrub_02", "grass_medium_01", "grass_medium_02", "grass_bermuda_01", "fern_02"):
                # 叶片/草簇（Color-Dilated RGBA）
                rgba_name = f"{m}_leaves_rgba" if EAL.does_asset_exist(f"{DEST_TEX}/{m}_leaves_rgba") else f"{m}_rgba"
                nor_name = f"{m}_leaves_nor_dx" if EAL.does_asset_exist(f"{DEST_TEX}/{m}_leaves_nor_dx") else f"{m}_nor_dx"
                rgh_name = f"{m}_leaves_rough" if EAL.does_asset_exist(f"{DEST_TEX}/{m}_leaves_rough") else f"{m}_Rough"
                tint = (1.15, 1.25, 0.92, 1.0) if "grass" in m or "fern" in m else (1.18, 1.24, 0.95, 1.0)
                mi = make_pbr_mi(
                    f"MI_PH_{m}_Leaf_{idx}",
                    mf,
                    {
                        "BaseColorRGBA": f"{DEST_TEX}/{rgba_name}",
                        "NormalMap": f"{DEST_TEX}/{nor_name}",
                        "RoughnessMap": f"{DEST_TEX}/{rgh_name}",
                    },
                    {"Tint": tint},
                )
                sm.set_material(idx, mi)
            elif "branch" in sn:
                bprefix = "branch" if EAL.does_asset_exist(f"{DEST_TEX}/{m}_branch_diff") else "branches"
                mi = make_pbr_mi(
                    f"MI_PH_{m}_Branch_{idx}",
                    mp,
                    {
                        "BaseColorMap": f"{DEST_TEX}/{m}_{bprefix}_diff",
                        "NormalMap": f"{DEST_TEX}/{m}_{bprefix}_nor_dx",
                        "RoughnessMap": f"{DEST_TEX}/{m}_{bprefix}_rough",
                    },
                    {"Tint": (1.10, 1.05, 0.95, 1.0)},
                    {"EmissiveBoost": 0.04, "Metallic": 0.0},
                )
                sm.set_material(idx, mi)
            else:
                # 树干或木桶
                met_val = 0.75 if ("metal" in sn or "iron" in sn or "ring" in sn) else 0.0
                mi = make_pbr_mi(
                    f"MI_PH_{m}_Body_{idx}",
                    mp,
                    {
                        "BaseColorMap": f"{DEST_TEX}/{m}_Diffuse",
                        "NormalMap": f"{DEST_TEX}/{m}_nor_dx",
                        "RoughnessMap": f"{DEST_TEX}/{m}_Rough",
                    },
                    {"Tint": (1.10, 1.06, 0.98, 1.0)},
                    {"EmissiveBoost": 0.04, "Metallic": met_val},
                )
                sm.set_material(idx, mi)

        EAL.save_loaded_asset(sm)
        b = sm.get_bounding_box()
        sz = b.max - b.min
        tris = sm.get_num_triangles(0)
        slot_names = [str(s.material_slot_name) for s in sm.static_materials]
        lines.append(
            f"{m} | tris={tris} | size=({sz.x:.1f},{sz.y:.1f},{sz.z:.1f}) | min=({b.min.x:.1f},{b.min.y:.1f},{b.min.z:.1f}) | slots={slot_names}"
        )

    out_path = r"D:\Agent-workspace\xiaoma-logic\Previews\polyhaven_bounds.txt"
    with open(out_path, "w", encoding="utf-8") as f:
        f.write("\n".join(lines))
    unreal.log(f"Saved {len(lines)} lines to {out_path}")


def main():
    import_meshes()
    import_textures()
    mf, mp, mv = build_pbr_master_materials()
    assign_materials_and_report(mf, mp, mv)


if __name__ == "__main__":
    main()
