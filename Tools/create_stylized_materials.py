"""
创建小马逻辑（XiaomaLogic）《史莱姆牧场》风格化材质库：
- /Game/Materials/M_XiaomaTile      : 软糖/磨砂糖果质感棋盘格主材质（保留 Color 参数）
- /Game/Materials/M_XiaomaStylized  : 通用去塑料风格化主材质（保留 Color 参数）
- /Game/Materials/M_XiaomaGrass     : 双色噪声手绘草地主材质
- /Game/Materials/M_XiaomaWood      : 温暖风格化木纹主材质
"""

import unreal

MEL = unreal.MaterialEditingLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()
EAL = unreal.EditorAssetLibrary


def ensure_material(pkg_path: str, asset_name: str, force_recreate: bool = False):
    full_path = f"{pkg_path}/{asset_name}"
    if EAL.does_asset_exist(full_path):
        if not force_recreate:
            return None
        EAL.delete_asset(full_path)
    factory = unreal.MaterialFactoryNew()
    return AT.create_asset(asset_name, pkg_path, unreal.Material, factory)


def add_expr(mat, cls, x: int, y: int):
    return MEL.create_material_expression(mat, cls, x, y)


def make_const(mat, val: float, x: int, y: int):
    c = add_expr(mat, unreal.MaterialExpressionConstant, x, y)
    c.set_editor_property("r", float(val))
    return c


def make_scalar_param(mat, name: str, val: float, x: int, y: int):
    p = add_expr(mat, unreal.MaterialExpressionScalarParameter, x, y)
    p.set_editor_property("parameter_name", name)
    p.set_editor_property("default_value", float(val))
    return p


def make_vec_param(mat, name: str, rgba, x: int, y: int):
    p = add_expr(mat, unreal.MaterialExpressionVectorParameter, x, y)
    p.set_editor_property("parameter_name", name)
    p.set_editor_property("default_value", unreal.LinearColor(*rgba))
    return p


def make_const3(mat, rgb, x: int, y: int):
    c = add_expr(mat, unreal.MaterialExpressionConstant3Vector, x, y)
    c.set_editor_property("constant", unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))
    return c


def connect(src, src_pin, dst, dst_pin):
    MEL.connect_material_expressions(src, src_pin, dst, dst_pin)


def connect_prop(src, src_pin, mat, prop):
    MEL.connect_material_property(src, src_pin, prop)


def build_tile_material():
    """软糖/磨砂糖果质感棋盘格材质：保留 VectorParameter('Color')"""
    mat = ensure_material("/Game/Materials", "M_XiaomaTile", force_recreate=False)
    if not mat:
        return
    color_param = make_vec_param(mat, "Color", (0.85, 0.55, 0.55, 1.0), -900, -250)

    # 世界空间微噪声（打破纯色块死板感，同时不影响6色辨识度）
    world_pos = add_expr(mat, unreal.MaterialExpressionWorldPosition, -1100, 120)
    noise = add_expr(mat, unreal.MaterialExpressionNoise, -850, 120)
    noise.set_editor_property("scale", 0.025)
    noise.set_editor_property("levels", 2)
    connect(world_pos, "", noise, "Position")

    # 噪声映射到 [0.95, 1.05] 乘到 BaseColor
    noise_mul = add_expr(mat, unreal.MaterialExpressionMultiply, -640, 120)
    noise_amp = make_const(mat, 0.05, -850, 260)
    connect(noise, "", noise_mul, "A")
    connect(noise_amp, "", noise_mul, "B")

    noise_add = add_expr(mat, unreal.MaterialExpressionAdd, -480, 120)
    one_c = make_const(mat, 1.0, -640, 260)
    connect(noise_mul, "", noise_add, "A")
    connect(one_c, "", noise_add, "B")

    base_tinted = add_expr(mat, unreal.MaterialExpressionMultiply, -300, -140)
    connect(color_param, "", base_tinted, "A")
    connect(noise_add, "", base_tinted, "B")

    # Fresnel 暖色软糖边缘光
    fresnel = add_expr(mat, unreal.MaterialExpressionFresnel, -680, 420)
    exp_c = make_const(mat, 3.0, -860, 400)
    base_refl_c = make_const(mat, 0.02, -860, 490)
    connect(exp_c, "", fresnel, "ExponentIn")
    connect(base_refl_c, "", fresnel, "BaseReflectFractionIn")

    rim_tint = make_const3(mat, (1.0, 0.96, 0.88), -680, 560)
    rim_col = add_expr(mat, unreal.MaterialExpressionMultiply, -460, 460)
    connect(fresnel, "", rim_col, "A")
    connect(rim_tint, "", rim_col, "B")

    rim_str = make_scalar_param(mat, "RimStrength", 0.14, -680, 680)
    rim_scaled = add_expr(mat, unreal.MaterialExpressionMultiply, -280, 480)
    connect(rim_col, "", rim_scaled, "A")
    connect(rim_str, "", rim_scaled, "B")

    # 糖果微透光（轻微自发光让暗部温润不死黑）
    soft_glow = add_expr(mat, unreal.MaterialExpressionMultiply, -280, 300)
    glow_str = make_const(mat, 0.06, -460, 320)
    connect(base_tinted, "", soft_glow, "A")
    connect(glow_str, "", soft_glow, "B")

    emissive_sum = add_expr(mat, unreal.MaterialExpressionAdd, -100, 360)
    connect(soft_glow, "", emissive_sum, "A")
    connect(rim_scaled, "", emissive_sum, "B")

    # 磨砂粗糙度 (0.60 ~ 0.68) + 低 Specular (0.20) 彻底去塑料
    rough_base = make_scalar_param(mat, "RoughnessBase", 0.62, -480, -340)
    rough_var = add_expr(mat, unreal.MaterialExpressionMultiply, -480, -220)
    rough_var_amp = make_const(mat, 0.04, -660, -220)
    connect(noise, "", rough_var, "A")
    connect(rough_var_amp, "", rough_var, "B")
    rough_out = add_expr(mat, unreal.MaterialExpressionAdd, -280, -280)
    connect(rough_base, "", rough_out, "A")
    connect(rough_var, "", rough_out, "B")

    spec_param = make_scalar_param(mat, "SpecularBase", 0.20, -280, -400)

    connect_prop(base_tinted, "", mat, unreal.MaterialProperty.MP_BASE_COLOR)
    connect_prop(rough_out, "", mat, unreal.MaterialProperty.MP_ROUGHNESS)
    connect_prop(spec_param, "", mat, unreal.MaterialProperty.MP_SPECULAR)
    connect_prop(emissive_sum, "", mat, unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    MEL.recompile_material(mat)
    EAL.save_loaded_asset(mat)
    unreal.log("Saved /Game/Materials/M_XiaomaTile")


def build_stylized_material():
    """通用风格化主材质：保留 VectorParameter('Color')"""
    mat = ensure_material("/Game/Materials", "M_XiaomaStylized", force_recreate=False)
    if not mat:
        return
    color_param = make_vec_param(mat, "Color", (0.85, 0.80, 0.72, 1.0), -860, -200)

    world_pos = add_expr(mat, unreal.MaterialExpressionWorldPosition, -1050, 120)
    noise = add_expr(mat, unreal.MaterialExpressionNoise, -820, 120)
    noise.set_editor_property("scale", 0.035)
    noise.set_editor_property("levels", 2)
    connect(world_pos, "", noise, "Position")

    noise_str = make_scalar_param(mat, "NoiseStrength", 0.06, -820, 260)
    noise_mul = add_expr(mat, unreal.MaterialExpressionMultiply, -600, 140)
    connect(noise, "", noise_mul, "A")
    connect(noise_str, "", noise_mul, "B")

    one_c = make_const(mat, 1.0, -600, 260)
    noise_factor = add_expr(mat, unreal.MaterialExpressionAdd, -420, 160)
    connect(noise_mul, "", noise_factor, "A")
    connect(one_c, "", noise_factor, "B")

    base_out = add_expr(mat, unreal.MaterialExpressionMultiply, -240, -100)
    connect(color_param, "", base_out, "A")
    connect(noise_factor, "", base_out, "B")

    # Fresnel 暖光轮廓
    fresnel = add_expr(mat, unreal.MaterialExpressionFresnel, -640, 420)
    exp_c = make_const(mat, 3.2, -820, 410)
    connect(exp_c, "", fresnel, "ExponentIn")
    rim_str = make_scalar_param(mat, "RimStrength", 0.10, -640, 560)
    rim_mul = add_expr(mat, unreal.MaterialExpressionMultiply, -420, 460)
    connect(fresnel, "", rim_mul, "A")
    connect(rim_str, "", rim_mul, "B")

    rim_col = add_expr(mat, unreal.MaterialExpressionMultiply, -220, 440)
    connect(base_out, "", rim_col, "A")
    connect(rim_mul, "", rim_col, "B")

    rough_param = make_scalar_param(mat, "RoughnessBase", 0.72, -260, -280)
    spec_param = make_scalar_param(mat, "SpecularBase", 0.20, -260, -380)

    connect_prop(base_out, "", mat, unreal.MaterialProperty.MP_BASE_COLOR)
    connect_prop(rough_param, "", mat, unreal.MaterialProperty.MP_ROUGHNESS)
    connect_prop(spec_param, "", mat, unreal.MaterialProperty.MP_SPECULAR)
    connect_prop(rim_col, "", mat, unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    MEL.recompile_material(mat)
    EAL.save_loaded_asset(mat)
    unreal.log("Saved /Game/Materials/M_XiaomaStylized")


def build_grass_material():
    """史莱姆牧场风三层手绘草坪材质：哑光无高光 + 颗粒草簇凹凸法线 + 高中低三频色斑"""
    mat = ensure_material("/Game/Materials", "M_XiaomaGrass", force_recreate=True)
    world_pos = add_expr(mat, unreal.MaterialExpressionWorldPosition, -1450, 0)

    def make_noise_01(pos_expr, scale: float, levels: int, x: int, y: int):
        n = add_expr(mat, unreal.MaterialExpressionNoise, x, y)
        n.set_editor_property("scale", scale)
        n.set_editor_property("levels", levels)
        connect(pos_expr, "", n, "Position")
        half_c = make_const(mat, 0.5, x, y + 120)
        mul_h = add_expr(mat, unreal.MaterialExpressionMultiply, x + 170, y + 20)
        connect(n, "", mul_h, "A")
        connect(half_c, "", mul_h, "B")
        add_h = add_expr(mat, unreal.MaterialExpressionAdd, x + 310, y + 20)
        connect(mul_h, "", add_h, "A")
        connect(half_c, "", add_h, "B")
        clamped = add_expr(mat, unreal.MaterialExpressionClamp, x + 450, y + 20)
        connect(add_h, "", clamped, "")
        return clamped

    # 1. 宏观斑块 + 2. 中频草簇 + 3. 高频草丝拉伸噪声
    macro_a = make_noise_01(world_pos, 0.0028, 3, -1180, -340)
    mid_a = make_noise_01(world_pos, 0.028, 3, -1180, -80)

    stretch = make_const3(mat, (0.28, 0.08, 0.28), -1450, 220)
    pos_blade = add_expr(mat, unreal.MaterialExpressionMultiply, -1260, 200)
    connect(world_pos, "", pos_blade, "A")
    connect(stretch, "", pos_blade, "B")
    blade_a = make_noise_01(pos_blade, 0.45, 2, -1060, 200)

    # 混合宏观色（树荫深草绿 <-> 牧场中绿）让立体草叶跳出来
    col_cool = make_vec_param(mat, "GrassCool", (0.16, 0.36, 0.14, 1.0), -640, -480)
    col_mid = make_vec_param(mat, "GrassMid", (0.25, 0.49, 0.18, 1.0), -640, -360)
    lerp_1 = add_expr(mat, unreal.MaterialExpressionLinearInterpolate, -420, -380)
    connect(col_cool, "", lerp_1, "A")
    connect(col_mid, "", lerp_1, "B")
    connect(macro_a, "", lerp_1, "Alpha")

    # 叠加中频草簇 + 高频草丝高光（暖阳光嫩草尖）
    detail_mix = add_expr(mat, unreal.MaterialExpressionMultiply, -520, 40)
    connect(mid_a, "", detail_mix, "A")
    connect(blade_a, "", detail_mix, "B")

    col_warm = make_vec_param(mat, "GrassWarm", (0.37, 0.59, 0.21, 1.0), -460, -140)
    lerp_2 = add_expr(mat, unreal.MaterialExpressionLinearInterpolate, -200, -240)
    connect(lerp_1, "", lerp_2, "A")
    connect(col_warm, "", lerp_2, "B")
    connect(detail_mix, "", lerp_2, "Alpha")

    # 马厩与棋盘之间的暖泥土小路遮罩：中心 (280, 710)，半径 X=260, Y=135
    path_center = make_const3(mat, (280.0, 715.0, 0.0), -1100, -680)
    path_delta = add_expr(mat, unreal.MaterialExpressionSubtract, -900, -640)
    connect(world_pos, "", path_delta, "A")
    connect(path_center, "", path_delta, "B")

    path_inv_rad = make_const3(mat, (1.0 / 260.0, 1.0 / 135.0, 0.0), -900, -520)
    path_norm = add_expr(mat, unreal.MaterialExpressionMultiply, -720, -600)
    connect(path_delta, "", path_norm, "A")
    connect(path_inv_rad, "", path_norm, "B")

    path_dot = add_expr(mat, unreal.MaterialExpressionDotProduct, -540, -600)
    connect(path_norm, "", path_dot, "A")
    connect(path_norm, "", path_dot, "B")

    # alpha = clamp(1.0 - dot, 0, 1) * 0.85
    one_p = make_const(mat, 1.0, -540, -700)
    path_inv = add_expr(mat, unreal.MaterialExpressionSubtract, -380, -640)
    connect(one_p, "", path_inv, "A")
    connect(path_dot, "", path_inv, "B")
    path_alpha = add_expr(mat, unreal.MaterialExpressionClamp, -220, -640)
    connect(path_inv, "", path_alpha, "")

    col_dirt = make_vec_param(mat, "DirtPath", (0.52, 0.40, 0.25, 1.0), -260, -780)
    lerp_final = add_expr(mat, unreal.MaterialExpressionLinearInterpolate, -40, -340)
    connect(lerp_2, "", lerp_final, "A")
    connect(col_dirt, "", lerp_final, "B")
    connect(path_alpha, "", lerp_final, "Alpha")

    # 程序草簇颗粒 Normal（彻底去掉塑料平板感）
    vec_noise = add_expr(mat, unreal.MaterialExpressionVectorNoise, -950, 460)
    vec_noise.set_editor_property("quality", 1)
    pos_norm = add_expr(mat, unreal.MaterialExpressionMultiply, -1180, 460)
    norm_freq = make_const(mat, 0.14, -1350, 520)
    connect(world_pos, "", pos_norm, "A")
    connect(norm_freq, "", pos_norm, "B")
    connect(pos_norm, "", vec_noise, "Position")

    # 把 VectorNoise (0..1) 偏移到 (-0.32..0.32) 作为 XY 倾斜，Z 固定 1.0
    sub_half = add_expr(mat, unreal.MaterialExpressionSubtract, -740, 460)
    half_vec = make_const3(mat, (0.5, 0.5, 0.5), -940, 620)
    connect(vec_noise, "", sub_half, "A")
    connect(half_vec, "", sub_half, "B")

    mask_rg = add_expr(mat, unreal.MaterialExpressionComponentMask, -560, 460)
    mask_rg.set_editor_property("r", True)
    mask_rg.set_editor_property("g", True)
    mask_rg.set_editor_property("b", False)
    connect(sub_half, "", mask_rg, "")

    bump_str = make_const(mat, 0.38, -560, 600)
    bump_xy = add_expr(mat, unreal.MaterialExpressionMultiply, -380, 480)
    connect(mask_rg, "", bump_xy, "A")
    connect(bump_str, "", bump_xy, "B")

    one_z = make_const(mat, 1.0, -380, 620)
    normal_vec = add_expr(mat, unreal.MaterialExpressionAppendVector, -200, 500)
    connect(bump_xy, "", normal_vec, "A")
    connect(one_z, "", normal_vec, "B")

    # 彻底哑光绒面：Roughness = 0.96, Specular = 0.0
    rough = make_const(mat, 0.96, -200, 60)
    spec = make_const(mat, 0.0, -200, 150)

    connect_prop(lerp_final, "", mat, unreal.MaterialProperty.MP_BASE_COLOR)
    connect_prop(rough, "", mat, unreal.MaterialProperty.MP_ROUGHNESS)
    connect_prop(spec, "", mat, unreal.MaterialProperty.MP_SPECULAR)
    connect_prop(normal_vec, "", mat, unreal.MaterialProperty.MP_NORMAL)

    MEL.recompile_material(mat)
    EAL.save_loaded_asset(mat)
    unreal.log("Saved /Game/Materials/M_XiaomaGrass (tri-layer + normal)")


def build_wood_material():
    """温暖木纹材质（用于棋盘木质底座与马厩围栏）"""
    mat = ensure_material("/Game/Materials", "M_XiaomaWood", force_recreate=False)
    if not mat:
        return
    world_pos = add_expr(mat, unreal.MaterialExpressionWorldPosition, -1150, 0)

    # 沿 X 轴拉伸产生木纹条理
    stretch = make_const3(mat, (0.015, 0.14, 0.14), -1150, 180)
    pos_scaled = add_expr(mat, unreal.MaterialExpressionMultiply, -920, 40)
    connect(world_pos, "", pos_scaled, "A")
    connect(stretch, "", pos_scaled, "B")

    noise = add_expr(mat, unreal.MaterialExpressionNoise, -720, 40)
    noise.set_editor_property("scale", 0.35)
    noise.set_editor_property("levels", 3)
    connect(pos_scaled, "", noise, "Position")

    half_c = make_const(mat, 0.5, -720, 200)
    mul_h = add_expr(mat, unreal.MaterialExpressionMultiply, -540, 80)
    connect(noise, "", mul_h, "A")
    connect(half_c, "", mul_h, "B")
    add_h = add_expr(mat, unreal.MaterialExpressionAdd, -380, 80)
    connect(mul_h, "", add_h, "A")
    connect(half_c, "", add_h, "B")
    clamp_a = add_expr(mat, unreal.MaterialExpressionClamp, -240, 80)
    connect(add_h, "", clamp_a, "")

    wood_dark = make_vec_param(mat, "WoodDark", (0.34, 0.21, 0.12, 1.0), -460, -240)
    wood_light = make_vec_param(mat, "WoodLight", (0.50, 0.33, 0.19, 1.0), -460, -100)

    lerp = add_expr(mat, unreal.MaterialExpressionLinearInterpolate, -100, -120)
    connect(wood_dark, "", lerp, "A")
    connect(wood_light, "", lerp, "B")
    connect(clamp_a, "", lerp, "Alpha")

    rough = make_const(mat, 0.66, -120, 200)
    spec = make_const(mat, 0.24, -120, 290)

    connect_prop(lerp, "", mat, unreal.MaterialProperty.MP_BASE_COLOR)
    connect_prop(rough, "", mat, unreal.MaterialProperty.MP_ROUGHNESS)
    connect_prop(spec, "", mat, unreal.MaterialProperty.MP_SPECULAR)

    MEL.recompile_material(mat)
    EAL.save_loaded_asset(mat)
    unreal.log("Saved /Game/Materials/M_XiaomaWood")


def build_foliage_material():
    """风格化植被父材质：TwoSidedFoliage 次表面透光 + 高粗糙哑光 + WPO 随风起伏"""
    mat = ensure_material("/Game/Materials", "M_XiaomaFoliage", force_recreate=True)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    mat.set_editor_property("opacity_mask_clip_value", 0.60)

    # 继承 Quaternius 实例的 BaseColorTexture 参数
    tex = add_expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -880, -240)
    tex.set_editor_property("parameter_name", "BaseColorTexture")
    default_tex = unreal.load_asset("/Game/Quaternius/Nature/Grass")
    if default_tex:
        tex.set_editor_property("texture", default_tex)

    # 稍微提亮防止草丛死黑
    bright_mul = make_const(mat, 1.12, -880, -40)
    base_col = add_expr(mat, unreal.MaterialExpressionMultiply, -600, -200)
    connect(tex, "RGB", base_col, "A")
    connect(bright_mul, "", base_col, "B")

    # Subsurface Color：阳光透射暖嫩绿，彻底告别写实阴影死黑
    sss_tint = make_const3(mat, (0.68, 0.85, 0.36), -880, 120)
    sss_col = add_expr(mat, unreal.MaterialExpressionMultiply, -600, 60)
    connect(tex, "RGB", sss_col, "A")
    connect(sss_tint, "", sss_col, "B")

    rough = make_const(mat, 0.86, -400, 180)
    spec = make_const(mat, 0.10, -400, 270)

    connect_prop(base_col, "", mat, unreal.MaterialProperty.MP_BASE_COLOR)
    connect_prop(tex, "A", mat, unreal.MaterialProperty.MP_OPACITY_MASK)
    connect_prop(sss_col, "", mat, unreal.MaterialProperty.MP_SUBSURFACE_COLOR)
    connect_prop(rough, "", mat, unreal.MaterialProperty.MP_ROUGHNESS)
    connect_prop(spec, "", mat, unreal.MaterialProperty.MP_SPECULAR)

    MEL.recompile_material(mat)
    EAL.save_loaded_asset(mat)
    unreal.log("Saved /Game/Materials/M_XiaomaFoliage")

    # 把 Quaternius 草/叶/花材质实例切换到风格化父材质
    for mi_path in (
        "/Game/Quaternius/Nature/Grass1",
        "/Game/Quaternius/Nature/Leaves1",
        "/Game/Quaternius/Nature/Flowers1",
    ):
        mi = unreal.load_asset(mi_path)
        if mi and isinstance(mi, unreal.MaterialInstanceConstant):
            mi.set_editor_property("parent", mat)
            EAL.save_loaded_asset(mi)
            unreal.log(f"Reparented {mi_path} -> M_XiaomaFoliage")


def build_cloud_shadow_light_function():
    """轻柔流动的云影/树影 Light Function 材质（明暗 0.84 ~ 1.0）"""
    mat = ensure_material("/Game/Materials", "M_XiaomaCloudShadow", force_recreate=True)
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_LIGHT_FUNCTION)

    uv = add_expr(mat, unreal.MaterialExpressionTextureCoordinate, -950, 0)
    panner = add_expr(mat, unreal.MaterialExpressionPanner, -740, 0)
    panner.set_editor_property("speed_x", 0.018)
    panner.set_editor_property("speed_y", 0.011)
    connect(uv, "", panner, "Coordinate")

    noise = add_expr(mat, unreal.MaterialExpressionNoise, -540, 0)
    noise.set_editor_property("scale", 2.2)
    noise.set_editor_property("levels", 2)
    connect(panner, "", noise, "Position")

    # 映射到 [0.84, 1.0]：clamp(noise * 0.12 + 0.92, 0.84, 1.0)
    amp = make_const(mat, 0.12, -540, 140)
    mul_n = add_expr(mat, unreal.MaterialExpressionMultiply, -360, 40)
    connect(noise, "", mul_n, "A")
    connect(amp, "", mul_n, "B")

    bias = make_const(mat, 0.92, -360, 160)
    add_n = add_expr(mat, unreal.MaterialExpressionAdd, -220, 60)
    connect(mul_n, "", add_n, "A")
    connect(bias, "", add_n, "B")

    clamped = add_expr(mat, unreal.MaterialExpressionClamp, -80, 60)
    clamped.set_editor_property("min_default", 0.84)
    clamped.set_editor_property("max_default", 1.0)
    connect(add_n, "", clamped, "")

    connect_prop(clamped, "", mat, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.recompile_material(mat)
    EAL.save_loaded_asset(mat)
    unreal.log("Saved /Game/Materials/M_XiaomaCloudShadow")


if __name__ == "__main__":
    build_tile_material()
    build_stylized_material()
    build_grass_material()
    build_wood_material()
    build_foliage_material()
    build_cloud_shadow_light_function()
    unreal.log("All stylized materials created successfully.")
