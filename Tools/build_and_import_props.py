"""Generate stylized 3D Apple, HintStar, and WoodBridge OBJs, import into /Game/Props, and create /Game/Materials/M_XiaomaIce."""

import math
from pathlib import Path
import unreal

ROOT = Path(__file__).resolve().parents[1]
OUT_DIR = ROOT / "ImportSource" / "Props"
OUT_DIR.mkdir(parents=True, exist_ok=True)


def write_obj(path: Path, groups):
    """groups: list of (group_name, mat_name, verts, faces_1based)"""
    lines = [f"# Generated stylized prop: {path.stem}", f"g {path.stem}"]
    v_offset = 1
    for _gname, mname, verts, faces in groups:
        lines.append(f"usemtl {mname}")
        for x, y, z in verts:
            lines.append(f"v {x:.5f} {y:.5f} {z:.5f}")
        for f in faces:
            idx_str = " ".join(str(i + v_offset - 1) for i in f)
            lines.append(f"f {idx_str}")
        v_offset += len(verts)
    path.write_text("\n".join(lines), encoding="utf-8")


def make_apple_obj(path: Path):
    # 1. 果身（极坐标旋转体，顶部和底部有自然果窝）
    rings, segs = 18, 24
    body_v = []
    for i in range(rings + 1):
        t = i / rings  # 0 (bottom) -> 1 (top)
        phi = t * math.pi
        r_base = math.sin(phi)
        # 上宽下略收，带自然苹果曲线；顶部/底部凹陷
        bulge = 0.86 + 0.24 * math.sin(t * math.pi * 0.85)
        dimple = 0.0
        if t > 0.82:
            dimple = -4.2 * ((t - 0.82) / 0.18) ** 2
        elif t < 0.16:
            dimple = 2.6 * ((0.16 - t) / 0.16) ** 2
        z = -18.0 * math.cos(phi) + dimple + 19.0
        r = 19.5 * r_base * bulge
        for j in range(segs):
            ang = 2.0 * math.pi * j / segs
            body_v.append((r * math.cos(ang), r * math.sin(ang), z))

    body_f = []
    for i in range(rings):
        for j in range(segs):
            jn = (j + 1) % segs
            a = 1 + i * segs + j
            b = 1 + i * segs + jn
            c = 1 + (i + 1) * segs + jn
            d = 1 + (i + 1) * segs + j
            body_f.append((a, b, c, d))

    # 2. 果蒂（略弯的棕褐色小圆柱）
    stem_v, stem_f = [], []
    s_rings, s_segs = 6, 8
    for i in range(s_rings + 1):
        u = i / s_rings
        cx = 2.2 * (u ** 1.6)
        cz = 34.0 + u * 9.5
        sr = 1.6 * (1.0 - 0.25 * u)
        for j in range(s_segs):
            ang = 2.0 * math.pi * j / s_segs
            stem_v.append((cx + sr * math.cos(ang), sr * math.sin(ang), cz))
    for i in range(s_rings):
        for j in range(s_segs):
            jn = (j + 1) % s_segs
            a = 1 + i * s_segs + j
            b = 1 + i * s_segs + jn
            c = 1 + (i + 1) * s_segs + jn
            d = 1 + (i + 1) * s_segs + j
            stem_f.append((a, b, c, d))

    # 3. 叶片（果蒂旁一片饱满小绿叶）
    leaf_v = [
        (1.5, 0.0, 38.5),
        (5.5, 3.8, 41.5),
        (11.5, 2.6, 42.8),
        (14.5, 0.0, 41.0),
        (11.5, -2.6, 42.8),
        (5.5, -3.8, 41.5),
        (7.5, 0.0, 43.2),
    ]
    leaf_f = [
        (1, 2, 7), (2, 3, 7), (3, 4, 7),
        (4, 5, 7), (5, 6, 7), (6, 1, 7),
        (1, 7, 2), (2, 7, 3), (3, 7, 4),
        (4, 7, 5), (5, 7, 6), (6, 7, 1),
    ]

    write_obj(path, [
        ("AppleBody", "Mat_AppleBody", body_v, body_f),
        ("AppleStem", "Mat_AppleStem", stem_v, stem_f),
        ("AppleLeaf", "Mat_AppleLeaf", leaf_v, leaf_f),
    ])


def make_star_obj(path: Path):
    # 立体五角星：在 XY 平面立起（朝向 XZ 平面），方便旋转展示
    verts = []
    # 前后两个中心凸点 + 中间一圈微凸过渡环 + 外圈10顶点
    verts.append((0.0, 9.5, 22.0))   # 1: front center
    verts.append((0.0, -9.5, 22.0))  # 2: back center
    r_outer, r_inner = 22.0, 9.8
    for k in range(10):
        ang = math.pi / 2.0 + k * math.pi / 5.0
        r = r_outer if k % 2 == 0 else r_inner
        verts.append((r * math.cos(ang), 0.0, 22.0 + r * math.sin(ang)))
    faces = []
    for k in range(10):
        kn = (k + 1) % 10
        v_cur = 3 + k
        v_nxt = 3 + kn
        faces.append((1, v_cur, v_nxt))
        faces.append((2, v_nxt, v_cur))
    write_obj(path, [("StarBody", "Mat_StarGold", verts, faces)])


def add_box(verts, faces, cx, cy, cz, sx, sy, sz):
    hx, hy, hz = sx * 0.5, sy * 0.5, sz * 0.5
    base = len(verts) + 1
    corners = [
        (cx - hx, cy - hy, cz - hz), (cx + hx, cy - hy, cz - hz),
        (cx + hx, cy + hy, cz - hz), (cx - hx, cy + hy, cz - hz),
        (cx - hx, cy - hy, cz + hz), (cx + hx, cy - hy, cz + hz),
        (cx + hx, cy + hy, cz + hz), (cx - hx, cy + hy, cz + hz),
    ]
    verts.extend(corners)
    box_f = [
        (0, 3, 2, 1), (4, 5, 6, 7),
        (0, 1, 5, 4), (2, 3, 7, 6),
        (1, 2, 6, 5), (3, 0, 4, 7),
    ]
    for f in box_f:
        faces.append(tuple(base + i for i in f))


def make_bridge_obj(path: Path):
    # 木桥尺寸：X 长 104cm，Y 宽 84cm，底部 Z=0
    plank_v, plank_f = [], []
    trim_v, trim_f = [], []

    # 6块横向桥面板，每块带轻微缝隙与高低变化
    for i in range(6):
        px = -43.5 + i * 17.4
        z_arch = 2.0 * math.sin((i / 5.0) * math.pi)
        add_box(plank_v, plank_f, px, 0.0, 7.0 + z_arch, 15.2, 82.0, 6.0)

    # 左右两根纵梁 + 四角短木桩 + 侧面护木
    add_box(trim_v, trim_f, 0.0, -37.0, 3.0, 102.0, 7.0, 6.0)
    add_box(trim_v, trim_f, 0.0,  37.0, 3.0, 102.0, 7.0, 6.0)
    for sx in (-44.0, 44.0):
        for sy in (-39.0, 39.0):
            add_box(trim_v, trim_f, sx, sy, 10.5, 8.0, 8.0, 21.0)
    # 两侧低矮扶手栏杆
    add_box(trim_v, trim_f, 0.0, -39.0, 18.0, 96.0, 5.0, 4.5)
    add_box(trim_v, trim_f, 0.0,  39.0, 18.0, 96.0, 5.0, 4.5)

    write_obj(path, [
        ("BridgePlanks", "Mat_BridgePlank", plank_v, plank_f),
        ("BridgeTrim", "Mat_BridgeTrim", trim_v, trim_f),
    ])


apple_obj = OUT_DIR / "Apple.obj"
star_obj = OUT_DIR / "HintStar.obj"
bridge_obj = OUT_DIR / "WoodBridge.obj"

make_apple_obj(apple_obj)
make_star_obj(star_obj)
make_bridge_obj(bridge_obj)

dest_props = "/Game/Props"
for obj_file in (apple_obj, star_obj, bridge_obj):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", str(obj_file))
    task.set_editor_property("destination_path", dest_props)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", True)
    task.set_editor_property("replace_existing", True)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    sm = unreal.load_asset(f"{dest_props}/{obj_file.stem}")
    if sm:
        b = sm.get_bounds()
        unreal.log(f"PROP_MESH: {sm.get_path_name()} mats={sm.get_num_sections(0)} origin={b.origin} extent={b.box_extent}")

# 赋予材质颜色到刚导入的 3 个 StaticMesh 材质或替换槽
def make_color_mi(name: str, color, roughness=0.55, metallic=0.0):
    base_mat = unreal.load_asset("/Game/Materials/M_XiaomaStylized")
    if not base_mat:
        return None
    mi_path = f"{dest_props}/{name}"
    if unreal.EditorAssetLibrary.does_asset_exist(mi_path):
        mi = unreal.load_asset(mi_path)
    else:
        factory = unreal.MaterialInstanceConstantFactoryNew()
        mi = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, dest_props, unreal.MaterialInstanceConstant, factory)
    mi.set_editor_property("parent", base_mat)
    unreal.MaterialEditingLibrary.set_material_instance_vector_parameter_value(mi, "Color", unreal.LinearColor(*color, 1.0))
    unreal.EditorAssetLibrary.save_asset(mi.get_path_name())
    return mi

mi_apple_body = make_color_mi("MI_AppleBody", (0.86, 0.14, 0.14))
mi_apple_stem = make_color_mi("MI_AppleStem", (0.36, 0.21, 0.11))
mi_apple_leaf = make_color_mi("MI_AppleLeaf", (0.20, 0.66, 0.24))
mi_star_gold  = make_color_mi("MI_HintStarGold", (1.0, 0.80, 0.18))
mi_br_plank   = make_color_mi("MI_BridgePlank", (0.64, 0.42, 0.24))
mi_br_trim    = make_color_mi("MI_BridgeTrim", (0.44, 0.27, 0.14))

apple_sm = unreal.load_asset(f"{dest_props}/Apple")
if apple_sm and mi_apple_body:
    apple_sm.set_material(0, mi_apple_body)
    if apple_sm.get_num_sections(0) > 1 and mi_apple_stem:
        apple_sm.set_material(1, mi_apple_stem)
    if apple_sm.get_num_sections(0) > 2 and mi_apple_leaf:
        apple_sm.set_material(2, mi_apple_leaf)
    unreal.EditorAssetLibrary.save_asset(apple_sm.get_path_name())

star_sm = unreal.load_asset(f"{dest_props}/HintStar")
if star_sm and mi_star_gold:
    star_sm.set_material(0, mi_star_gold)
    unreal.EditorAssetLibrary.save_asset(star_sm.get_path_name())

bridge_sm = unreal.load_asset(f"{dest_props}/WoodBridge")
if bridge_sm and mi_br_plank:
    wood_mat = unreal.load_asset("/Game/FarmVillage/MI_WoodTrim") or mi_br_plank
    bridge_sm.set_material(0, wood_mat)
    if bridge_sm.get_num_sections(0) > 1 and mi_br_trim:
        bridge_sm.set_material(1, mi_br_trim)
    unreal.EditorAssetLibrary.save_asset(bridge_sm.get_path_name())

# 创建低粗糙度、带边缘白霜 Fresnel 反射的冰面材质 /Game/Materials/M_XiaomaIce
ice_path = "/Game/Materials/M_XiaomaIce"
if unreal.EditorAssetLibrary.does_asset_exist(ice_path):
    ice_mat = unreal.load_asset(ice_path)
else:
    mat_factory = unreal.MaterialFactoryNew()
    ice_mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset("M_XiaomaIce", "/Game/Materials", unreal.Material, mat_factory)

mel = unreal.MaterialEditingLibrary
mel.delete_all_material_expressions(ice_mat)
ice_mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
ice_mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
ice_mat.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE)

c_ice = mel.create_material_expression(ice_mat, unreal.MaterialExpressionConstant3Vector, -420, -180)
c_ice.set_editor_property("constant", unreal.LinearColor(0.60, 0.88, 1.0, 1.0))

c_frost = mel.create_material_expression(ice_mat, unreal.MaterialExpressionConstant3Vector, -420, 40)
c_frost.set_editor_property("constant", unreal.LinearColor(0.94, 0.99, 1.0, 1.0))

fresnel = mel.create_material_expression(ice_mat, unreal.MaterialExpressionFresnel, -420, 220)
fresnel.set_editor_property("exponent", 2.4)
fresnel.set_editor_property("base_reflect_fraction", 0.08)

lerp_col = mel.create_material_expression(ice_mat, unreal.MaterialExpressionLinearInterpolate, -160, -80)
mel.connect_material_expressions(c_ice, "", lerp_col, "A")
mel.connect_material_expressions(c_frost, "", lerp_col, "B")
mel.connect_material_expressions(fresnel, "", lerp_col, "Alpha")

c_rough = mel.create_material_expression(ice_mat, unreal.MaterialExpressionConstant, -180, 120)
c_rough.set_editor_property("r", 0.08)

c_spec = mel.create_material_expression(ice_mat, unreal.MaterialExpressionConstant, -180, 200)
c_spec.set_editor_property("r", 0.92)

c_opac_a = mel.create_material_expression(ice_mat, unreal.MaterialExpressionConstant, -360, 360)
c_opac_a.set_editor_property("r", 0.68)
c_opac_b = mel.create_material_expression(ice_mat, unreal.MaterialExpressionConstant, -360, 430)
c_opac_b.set_editor_property("r", 0.96)
lerp_opac = mel.create_material_expression(ice_mat, unreal.MaterialExpressionLinearInterpolate, -160, 360)
mel.connect_material_expressions(c_opac_a, "", lerp_opac, "A")
mel.connect_material_expressions(c_opac_b, "", lerp_opac, "B")
mel.connect_material_expressions(fresnel, "", lerp_opac, "Alpha")

c_emissive = mel.create_material_expression(ice_mat, unreal.MaterialExpressionMultiply, -160, 260)
c_emissive_scale = mel.create_material_expression(ice_mat, unreal.MaterialExpressionConstant, -360, 280)
c_emissive_scale.set_editor_property("r", 0.25)
mel.connect_material_expressions(fresnel, "", c_emissive, "A")
mel.connect_material_expressions(c_emissive_scale, "", c_emissive, "B")

mel.connect_material_property(lerp_col, "", unreal.MaterialProperty.MP_BASE_COLOR)
mel.connect_material_property(c_rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
mel.connect_material_property(c_spec, "", unreal.MaterialProperty.MP_SPECULAR)
mel.connect_material_property(lerp_opac, "", unreal.MaterialProperty.MP_OPACITY)
mel.connect_material_property(c_emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

mel.recompile_material(ice_mat)
unreal.EditorAssetLibrary.save_asset(ice_mat.get_path_name())
unreal.EditorAssetLibrary.save_directory(dest_props, only_if_is_dirty=False, recursive=True)
unreal.log("PROPS_AND_ICE_READY")
