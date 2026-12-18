"""
重构 /Game/Maps/Main 场景与光照（修复 Rotator(roll, pitch, yaw) 轴向、包围盒贴地与连续围栏）：
1. 强制所有建筑、围栏、水井、手推车、木桶、干草垛与树木 Pitch=0, Roll=0 完全水平直立
2. 所有接地物体按世界包围盒底面精确贴齐 GroundZ=-45，不悬空不半埋
3. 围栏按单段实测长度 (20641 * 0.0095 = 196uu) 首尾连续相接，围绕棋盘留出 3.5~4m 干净庭院
4. 主体农舍紧贴六色小马木台正后方，删掉 Silo 砖塔与杂乱异物
5. 全量校验所有 QEnv_* 演员的旋转、贴地高度与棋盘安全净空区
"""

import unreal

EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()
level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

GZ = -45.0


def set_actor_material(actor, mat):
    if not actor or not mat:
        return
    for comp in actor.get_components_by_class(unreal.StaticMeshComponent):
        for idx in range(max(1, comp.get_num_materials())):
            comp.set_material(idx, mat)


def snap_to_ground(actor, target_z: float = GZ):
    """按世界包围盒底面精确贴齐地表高度，绝不悬空或半埋"""
    if not actor:
        return
    origin, extent = actor.get_actor_bounds(False)
    bottom_z = origin.z - extent.z
    dz = target_z - bottom_z
    if abs(dz) > 0.05:
        loc = actor.get_actor_location()
        actor.set_actor_location(unreal.Vector(loc.x, loc.y, loc.z + dz), False, False)


def spawn_mesh(
    asset_path: str,
    label: str,
    loc,
    rot_yaw: float,
    scale,
    collision: bool = False,
    snap_ground: bool = False,
):
    mesh = unreal.load_asset(asset_path)
    if not mesh:
        unreal.log_warning(f"Missing asset: {asset_path}")
        return None
    # 重要：UE5 Python unreal.Rotator 构造函数顺序为 (roll, pitch, yaw)！
    # 强制锁死 roll=0.0, pitch=0.0，确保水平直立
    actor = actors_sub.spawn_actor_from_class(
        unreal.StaticMeshActor,
        unreal.Vector(*loc),
        unreal.Rotator(roll=0.0, pitch=0.0, yaw=float(rot_yaw)),
    )
    actor.set_actor_label(label)
    actor.set_actor_scale3d(unreal.Vector(*scale))
    smc = actor.static_mesh_component
    smc.set_static_mesh(mesh)
    smc.set_collision_enabled(
        unreal.CollisionEnabled.QUERY_AND_PHYSICS if collision else unreal.CollisionEnabled.NO_COLLISION
    )
    if snap_ground:
        snap_to_ground(actor, GZ)
    return actor


def unify_cross_pack_materials():
    """统一 KayKit 植被与 FarmVillage 道具材质，柔和低高光、无死黑阴影"""
    mat_stylized = unreal.load_asset("/Game/Materials/M_XiaomaStylized")

    mk_path = "/Game/Materials/M_KayKitStylized"
    if EAL.does_asset_exist(mk_path):
        mk = unreal.load_asset(mk_path)
    else:
        mk = AT.create_asset("M_KayKitStylized", "/Game/Materials", unreal.Material, unreal.MaterialFactoryNew())
    mk.set_editor_property("used_with_instanced_static_meshes", True)

    ftex = unreal.load_asset("/Game/KayKit/Nature/forest_texture")
    k_mi = unreal.load_asset("/Game/KayKit/Nature/forest")
    if k_mi and isinstance(k_mi, unreal.MaterialInstanceConstant):
        k_mi.set_editor_property("parent", mk)
        if ftex:
            MEL.set_material_instance_texture_parameter_value(k_mi, "BaseColorTexture", ftex)
        EAL.save_loaded_asset(k_mi)

    farm_palette = {
        "/Game/FarmVillage/Brown":     (0.46, 0.30, 0.18),
        "/Game/FarmVillage/DarkRed":   (0.76, 0.32, 0.28),
        "/Game/FarmVillage/LightRed":  (0.86, 0.45, 0.39),
        "/Game/FarmVillage/White":     (0.95, 0.91, 0.82),
        "/Game/FarmVillage/Grey":      (0.70, 0.68, 0.64),
        "/Game/FarmVillage/DarkGrey":  (0.42, 0.41, 0.40),
        "/Game/FarmVillage/RoofBlack": (0.36, 0.31, 0.29),
    }
    if mat_stylized:
        for m_path, rgb in farm_palette.items():
            if not EAL.does_asset_exist(m_path):
                continue
            mi_name = m_path.split("/")[-1] + "_Stylized"
            mi_full = f"/Game/Materials/{mi_name}"
            if EAL.does_asset_exist(mi_full):
                mi = unreal.load_asset(mi_full)
            else:
                mi = AT.create_asset(
                    mi_name, "/Game/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew()
                )
            mi.set_editor_property("parent", mat_stylized)
            MEL.set_material_instance_vector_parameter_value(mi, "Color", unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))
            MEL.set_material_instance_scalar_parameter_value(mi, "RoughnessBase", 0.82)
            MEL.set_material_instance_scalar_parameter_value(mi, "SpecularBase", 0.12)
            MEL.set_material_instance_scalar_parameter_value(mi, "RimStrength", 0.12)
            EAL.save_loaded_asset(mi)

            old_mat = unreal.load_asset(m_path)
            for asset_path in EAL.list_assets("/Game/FarmVillage", recursive=False):
                sm = unreal.load_asset(asset_path)
                if isinstance(sm, unreal.StaticMesh):
                    changed = False
                    for idx, slot in enumerate(sm.static_materials):
                        if slot.material_interface == old_mat:
                            sm.set_material(idx, mi)
                            changed = True
                    if changed:
                        EAL.save_loaded_asset(sm)


def build_fairytale_cottage():
    """
    在六色小马木台正后方 (Y=930..1395, 居中 X=280) 拼装 100% 水平直立、严丝合缝的童话牧场农舍：
    - 左翼主山墙 (X in [-160, 280], Y in [930, 1370]): 双拱门马厩底廊 + 暖瓦斜坡顶 + 山墙窗花箱 + 左侧烟囱
    - 右翼小屋 (X in [280, 720], Y in [955, 1395]): 双百叶窗与花箱 + 横向暖瓦顶 + 老虎窗
    """
    S = 0.011
    SV = (S, S, S)
    H = 330.0  # 一层墙高 (30000 * 0.011)

    # 1) 左侧主山墙（底面在 Z=GZ，全墙体 Pitch=0, Roll=0）
    spawn_mesh("/Game/MedievalVillage/Wall_Arch", "QEnv_House_L_Arch1", (-50.0, 930.0, GZ), 180.0, SV, snap_ground=True)
    spawn_mesh("/Game/MedievalVillage/Wall_Arch", "QEnv_House_L_Arch2", (170.0, 930.0, GZ), 180.0, SV, snap_ground=True)

    spawn_mesh("/Game/MedievalVillage/Wall_Plaster_WoodGrid", "QEnv_House_L_SideL1", (-160.0, 1040.0, GZ), -90.0, SV, snap_ground=True)
    spawn_mesh("/Game/MedievalVillage/Wall_Plaster_Straight", "QEnv_House_L_SideL2", (-160.0, 1260.0, GZ), -90.0, SV, snap_ground=True)
    spawn_mesh("/Game/MedievalVillage/Wall_Plaster_Straight", "QEnv_House_L_Back1", (-50.0, 1370.0, GZ), 0.0, SV, snap_ground=True)
    spawn_mesh("/Game/MedievalVillage/Wall_Plaster_Straight", "QEnv_House_L_Back2", (170.0, 1370.0, GZ), 0.0, SV, snap_ground=True)
    spawn_mesh("/Game/MedievalVillage/Wall_Plaster_Straight", "QEnv_House_L_SideR1", (280.0, 1040.0, GZ), 90.0, SV, snap_ground=True)
    spawn_mesh("/Game/MedievalVillage/Wall_Plaster_Straight", "QEnv_House_L_SideR2", (280.0, 1260.0, GZ), 90.0, SV, snap_ground=True)

    # 地板与封闭顶板
    for idx, (fx, fy) in enumerate([(-50.0, 1040.0), (170.0, 1040.0), (-50.0, 1260.0), (170.0, 1260.0)]):
        spawn_mesh("/Game/MedievalVillage/Floor_Brick", f"QEnv_House_L_Floor{idx}", (fx, fy, GZ + 2.0), 0.0, SV)
        spawn_mesh("/Game/MedievalVillage/Floor_WoodDark", f"QEnv_House_L_Ceil{idx}", (fx, fy, GZ + H), 0.0, SV)

    # 左翼前后山墙与暖瓦斜坡屋顶
    spawn_mesh("/Game/MedievalVillage/Roof_Front_Brick4", "QEnv_House_L_GableF", (60.0, 930.0, GZ + H), 180.0, (0.010, 0.010, 0.010))
    spawn_mesh("/Game/MedievalVillage/Roof_Front_Brick4", "QEnv_House_L_GableB", (60.0, 1370.0, GZ + H), 0.0, (0.010, 0.010, 0.010))
    spawn_mesh("/Game/MedievalVillage/Roof_RoundTiles_4x6", "QEnv_House_L_Roof", (60.0, 1150.0, GZ + H - 8.0), 0.0, (0.0096, 0.0074, 0.0102))

    # 山墙小窗与花箱
    spawn_mesh("/Game/MedievalVillage/Window_Wide_Flat1", "QEnv_House_L_GableWin", (60.0, 922.0, GZ + H + 35.0), 180.0, (0.0075, 0.0075, 0.0075))
    spawn_mesh("/Game/Quaternius/Props/Crate_Wooden", "QEnv_House_L_WinBox", (60.0, 906.0, GZ + H + 72.0), 0.0, (1.15, 0.36, 0.30))
    spawn_mesh("/Game/Quaternius/Nature/Flower_3_Group", "QEnv_House_L_WinFlw", (60.0, 904.0, GZ + H + 84.0), 15.0, (0.40, 0.40, 0.32))

    # 左侧石烟囱
    spawn_mesh("/Game/MedievalVillage/Prop_Chimney", "QEnv_House_Chimney", (-165.0, 1090.0, GZ), -90.0, (0.011, 0.011, 0.023), snap_ground=True)

    # 2) 右侧翼房（X in [280, 720], Y in [955, 1395]）
    spawn_mesh("/Game/MedievalVillage/Wall_Plaster_Window_Wide_Flat", "QEnv_House_R_WinW1", (390.0, 955.0, GZ), 180.0, SV, snap_ground=True)
    spawn_mesh("/Game/MedievalVillage/Wall_Plaster_Window_Wide_Flat", "QEnv_House_R_WinW2", (610.0, 955.0, GZ), 180.0, SV, snap_ground=True)
    spawn_mesh("/Game/MedievalVillage/Window_Wide_Flat1", "QEnv_House_R_Win1", (390.0, 955.0, GZ), 180.0, SV)
    spawn_mesh("/Game/MedievalVillage/Window_Wide_Flat1", "QEnv_House_R_Win2", (610.0, 955.0, GZ), 180.0, SV)
    spawn_mesh("/Game/MedievalVillage/WindowShutters_Wide_Flat_Open", "QEnv_House_R_Shut1", (390.0, 955.0, GZ), 180.0, SV)
    spawn_mesh("/Game/MedievalVillage/WindowShutters_Wide_Flat_Open", "QEnv_House_R_Shut2", (610.0, 955.0, GZ), 180.0, SV)

    for idx, wx in enumerate((390.0, 610.0)):
        spawn_mesh("/Game/Quaternius/Props/Crate_Wooden", f"QEnv_House_R_Box{idx}", (wx, 926.0, GZ + 78.0), 0.0, (1.15, 0.36, 0.30))
        spawn_mesh("/Game/Quaternius/Nature/Flower_4_Group", f"QEnv_House_R_Flw{idx}", (wx, 924.0, GZ + 88.0), 25.0 * idx, (0.40, 0.40, 0.32))

    spawn_mesh("/Game/MedievalVillage/Wall_Plaster_WoodGrid", "QEnv_House_R_SideR1", (720.0, 1065.0, GZ), 90.0, SV, snap_ground=True)
    spawn_mesh("/Game/MedievalVillage/Wall_Plaster_Straight", "QEnv_House_R_SideR2", (720.0, 1285.0, GZ), 90.0, SV, snap_ground=True)
    spawn_mesh("/Game/MedievalVillage/Wall_Plaster_Straight", "QEnv_House_R_Back1", (390.0, 1395.0, GZ), 0.0, SV, snap_ground=True)
    spawn_mesh("/Game/MedievalVillage/Wall_Plaster_Straight", "QEnv_House_R_Back2", (610.0, 1395.0, GZ), 0.0, SV, snap_ground=True)
    spawn_mesh("/Game/MedievalVillage/Roof_Front_Brick4", "QEnv_House_R_GableR", (720.0, 1175.0, GZ + H), 90.0, (0.010, 0.010, 0.010))
    spawn_mesh("/Game/MedievalVillage/Roof_RoundTiles_4x6", "QEnv_House_R_Roof", (500.0, 1175.0, GZ + H - 8.0), 90.0, (0.0096, 0.0074, 0.0102))
    spawn_mesh("/Game/MedievalVillage/Roof_Dormer_RoundTile", "QEnv_House_R_Dormer", (500.0, 1075.0, GZ + H + 72.0), -90.0, (0.0085, 0.0085, 0.0085))


def build_fence_courtyard_and_props():
    """
    Prop_WoodenFence_Single 沿局部 X 轴延伸（20641 * 0.0095 = 196.1uu）：
    - Yaw=0 沿世界 X 延伸（步长 196uu）
    - Yaw=90 沿世界 Y 延伸（步长 196uu）
    - 所有围栏、干草垛、木桶、水井、手推车按世界包围盒底面精确贴齐 GZ=-45
    """
    FS = (0.0095, 0.0095, 0.0095)
    fence_segments = [
        # 前栏（Y=-155，X 步长 196，中间留 168uu 给踏脚石出口）
        ("QEnv_Fence_F_L1", (-292.0, -155.0, GZ), 0.0),
        ("QEnv_Fence_F_L2", (-96.0, -155.0, GZ), 0.0),
        ("QEnv_Fence_F_L3", (100.0, -155.0, GZ), 0.0),
        ("QEnv_Fence_F_R1", (462.0, -155.0, GZ), 0.0),
        ("QEnv_Fence_F_R2", (658.0, -155.0, GZ), 0.0),
        ("QEnv_Fence_F_R3", (854.0, -155.0, GZ), 0.0),
        # 左栏（X=-390，Y 步长 196，从 -155 到 +629 首尾相接）
        ("QEnv_Fence_L1", (-390.0, -57.0, GZ), 90.0),
        ("QEnv_Fence_L2", (-390.0, 139.0, GZ), 90.0),
        ("QEnv_Fence_L3", (-390.0, 335.0, GZ), 90.0),
        ("QEnv_Fence_L4", (-390.0, 531.0, GZ), 90.0),
        # 左上 45° 斜角连至房屋前廊 (-390, 629) -> (-160, 859)
        ("QEnv_Fence_CL1", (-321.0, 698.0, GZ), 45.0),
        ("QEnv_Fence_CL2", (-229.0, 790.0, GZ), 45.0),
        # 右栏（X=+950，Y 步长 196，从 -155 到 +629 首尾相接）
        ("QEnv_Fence_R1", (950.0, -57.0, GZ), 90.0),
        ("QEnv_Fence_R2", (950.0, 139.0, GZ), 90.0),
        ("QEnv_Fence_R3", (950.0, 335.0, GZ), 90.0),
        ("QEnv_Fence_R4", (950.0, 531.0, GZ), 90.0),
        # 右上 45° 斜角连至房屋前廊 (950, 629) -> (720, 859)
        ("QEnv_Fence_CR1", (881.0, 698.0, GZ), -45.0),
        ("QEnv_Fence_CR2", (789.0, 790.0, GZ), -45.0),
    ]
    for lbl, loc, yaw in fence_segments:
        spawn_mesh("/Game/MedievalVillage/Prop_WoodenFence_Single", lbl, loc, yaw, FS, snap_ground=True)

    # 围栏内角整齐点缀高精细 PBR 干草垛（thatch_roof_angled 2K PBR）与 Poly Haven PBR 木桶
    # 左上角
    # Keep the pasture exits and the two paths alongside the board open.
    spawn_mesh("/Game/FarmVillage/HayBale", "QEnv_Hay_TL1", (-299.0, 545.0, GZ), 25.0, (1.05, 1.05, 1.05), snap_ground=True)
    spawn_mesh("/Game/FarmVillage/Barrel_Apples", "QEnv_Barrel_TL", (-291.0, 410.0, GZ), 15.0, (1.05, 1.05, 1.05), snap_ground=True)
    # 右上角（3 捆叠放干草垛 + 木桶）
    h1 = spawn_mesh("/Game/FarmVillage/HayBale", "QEnv_Hay_TR1", (846.0, 570.0, GZ), -25.0, (1.05, 1.05, 1.05), snap_ground=True)
    spawn_mesh("/Game/FarmVillage/HayBale", "QEnv_Hay_TR2", (867.0, 482.0, GZ), -25.0, (1.05, 1.05, 1.05), snap_ground=True)
    if h1:
        o, e = h1.get_actor_bounds(False)
        top_z = o.z + e.z
        spawn_mesh("/Game/FarmVillage/HayBale", "QEnv_Hay_TR3", (857.0, 551.0, top_z - 4.0), -20.0, (1.00, 1.00, 1.00))
    spawn_mesh("/Game/FarmVillage/Barrel", "QEnv_Barrel_TR", (882.0, 381.0, GZ), 40.0, (1.05, 1.05, 1.05), snap_ground=True)
    # 左下角 & 右下角
    spawn_mesh("/Game/FarmVillage/HayBale", "QEnv_Hay_BL1", (-295.0, -35.0, GZ), 85.0, (1.05, 1.05, 1.05), snap_ground=True)
    spawn_mesh("/Game/FarmVillage/Barrel", "QEnv_Barrel_BL", (-310.0, 75.0, GZ), 20.0, (1.05, 1.05, 1.05), snap_ground=True)
    spawn_mesh("/Game/FarmVillage/Barrel", "QEnv_Barrel_BR", (870.0, -55.0, GZ), 55.0, (1.05, 1.05, 1.05), snap_ground=True)

    # 左侧栏外：小推车；右侧栏外：水井（全部水平直立贴地）
    spawn_mesh("/Game/MedievalVillage/Prop_Wagon", "QEnv_Wagon_OutsideL", (-595.0, 165.0, GZ), -25.0, (0.011, 0.011, 0.011), snap_ground=True)
    spawn_mesh("/Game/FarmVillage/Well", "QEnv_Well_OutsideR", (1140.0, 115.0, GZ), -20.0, (1.05, 1.05, 1.05), snap_ground=True)


def validate_all_qenv_actors():
    """全量检测所有 QEnv_* 演员：必须 Pitch=0, Roll=0、不落入棋盘安全净空区、不异常悬空/深埋"""
    errors = []
    count = 0
    for a in actors_sub.get_all_level_actors():
        lbl = a.get_actor_label()
        if not lbl.startswith("QEnv_") or lbl == "QEnv_SkyAtmosphere":
            continue
        count += 1
        rot = a.get_actor_rotation()
        if abs(rot.pitch) > 0.1 or abs(rot.roll) > 0.1:
            errors.append(f"{lbl} tilted rot=({rot.roll:.1f},{rot.pitch:.1f},{rot.yaw:.1f})")
        origin, extent = a.get_actor_bounds(False)
        min_z = origin.z - extent.z
        # 屋顶/窗/二楼部件允许在上方，地面道具/底层墙/栅栏/树木必须在 GZ 附近
        is_upper = any(k in lbl for k in ("_Roof", "_Gable", "_Ceil", "_Dormer", "_Win", "_Shut", "_Box", "_Flw", "_Hay_TR3"))
        if not is_upper and (min_z < GZ - 12.0 or min_z > GZ + 12.0):
            errors.append(f"{lbl} bad ground Z min_z={min_z:.1f} (expected {GZ})")
        if -100.0 <= origin.x <= 660.0 and -100.0 <= origin.y <= 660.0:
            errors.append(f"{lbl} inside board safety zone ({origin.x:.1f},{origin.y:.1f})")
    unreal.log(f"Validated {count} QEnv actors, errors={len(errors)}")
    for e in errors:
        unreal.log_error(e)
    assert not errors, f"QEnv validation failed: {errors}"


def main():
    unify_cross_pack_materials()
    assert level_editor.load_level("/Game/Maps/Main")

    mat_grass = unreal.load_asset("/Game/Materials/M_XiaomaGrass")
    mat_wood = unreal.load_asset("/Game/Materials/M_XiaomaWood")
    mat_stylized = unreal.load_asset("/Game/Materials/M_XiaomaStylized")

    mat_cream_path = "/Game/Materials/MI_XiaomaCream"
    if EAL.does_asset_exist(mat_cream_path):
        mi_cream = unreal.load_asset(mat_cream_path)
    else:
        mi_cream = AT.create_asset(
            "MI_XiaomaCream", "/Game/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew()
        )
    if mi_cream and mat_stylized:
        mi_cream.set_editor_property("parent", mat_stylized)
        MEL.set_material_instance_vector_parameter_value(mi_cream, "Color", unreal.LinearColor(0.92, 0.86, 0.74, 1.0))
        MEL.set_material_instance_scalar_parameter_value(mi_cream, "RoughnessBase", 0.78)
        MEL.set_material_instance_scalar_parameter_value(mi_cream, "SpecularBase", 0.14)
        EAL.save_loaded_asset(mi_cream)

    remove_prefixes = ("树干_", "树冠_", "树冠亮点_", "花丛_", "花心_", "QEnv_")
    actors = actors_sub.get_all_level_actors()
    removed = 0
    has_sky_atmosphere = False
    sky_light_comp = None

    for a in list(actors):
        lbl = a.get_actor_label()
        if lbl.startswith(remove_prefixes):
            actors_sub.destroy_actor(a)
            removed += 1
            continue
        if isinstance(a, unreal.SkyAtmosphere) or a.get_component_by_class(unreal.SkyAtmosphereComponent):
            has_sky_atmosphere = True

        if lbl == "软草地":
            a.set_actor_scale3d(unreal.Vector(180.0, 180.0, 0.50))
            set_actor_material(a, mat_grass)
        elif lbl == "棋盘木质底座" or lbl.startswith("待命栅栏柱_") or lbl.startswith("待命后柱_") or lbl.startswith("待命前横栏_") or lbl.startswith("待命后横栏_") or lbl == "待命区地台":
            set_actor_material(a, mat_wood)
        elif lbl == "棋盘浅色基座":
            set_actor_material(a, mi_cream)
        elif lbl == "温暖主光":
            a.set_actor_rotation(unreal.Rotator(roll=0.0, pitch=-50.0, yaw=-35.0), False)
            lc = a.get_component_by_class(unreal.DirectionalLightComponent)
            if lc:
                lc.set_intensity(3.4)
                lc.set_light_color(unreal.LinearColor(1.0, 0.95, 0.84, 1.0))
                lc.set_editor_property("shadow_bias", 0.45)
                lc.set_editor_property("light_source_angle", 3.8)
                lf = unreal.load_asset("/Game/Materials/M_XiaomaCloudShadow")
                if lf:
                    lc.set_light_function_material(lf)
                    lc.set_light_function_scale(unreal.Vector(2400.0, 2400.0, 2400.0))
        elif lbl == "环境补光":
            lc = a.get_component_by_class(unreal.SkyLightComponent)
            if lc:
                sky_light_comp = lc
                lc.set_editor_property("real_time_capture", False)
                lc.set_editor_property("source_type", unreal.SkyLightSourceType.SLS_CAPTURED_SCENE)
                lc.set_intensity(1.65)
                lc.set_light_color(unreal.LinearColor(0.86, 0.93, 1.0, 1.0))

    if not has_sky_atmosphere:
        sky_atmo = actors_sub.spawn_actor_from_class(unreal.SkyAtmosphere, unreal.Vector(0.0, 0.0, 0.0), unreal.Rotator(0.0, 0.0, 0.0))
        sky_atmo.set_actor_label("QEnv_SkyAtmosphere")

    if sky_light_comp:
        sky_light_comp.recapture_sky()

    unreal.log(f"Destroyed {removed} legacy/old QEnv actors")

    build_fairytale_cottage()
    build_fence_courtyard_and_props()

    # 外围框景风格化真树木（Quaternius CommonTree_1/2/3，与全局吉卜力翠绿草地风格完全统一）
    frame_trees = [
        ("/Game/Quaternius/Nature/CommonTree_1", "QEnv_FrameTree_L1", (-890.0, -140.0, GZ), 25.0, (0.95, 0.95, 0.98)),
        ("/Game/Quaternius/Nature/CommonTree_2", "QEnv_FrameTree_L2", (-740.0, 620.0, GZ), 95.0, (1.02, 1.02, 1.05)),
        ("/Game/Quaternius/Nature/CommonTree_3", "QEnv_FrameTree_R1", (1340.0, -60.0, GZ), 140.0, (0.85, 0.85, 0.88)),
        ("/Game/Quaternius/Nature/CommonTree_1", "QEnv_FrameTree_R2", (1280.0, 640.0, GZ), 220.0, (1.05, 1.05, 1.08)),
        ("/Game/Quaternius/Nature/CommonTree_2", "QEnv_FrameTree_BL", (-560.0, 1320.0, GZ), 60.0, (1.08, 1.08, 1.12)),
        ("/Game/Quaternius/Nature/CommonTree_3", "QEnv_FrameTree_BR", (1140.0, 1340.0, GZ), 185.0, (0.92, 0.92, 0.95)),
    ]
    for path, lbl, loc, yaw, scl in frame_trees:
        spawn_mesh(path, lbl, loc, yaw, scl, snap_ground=True)

    validate_all_qenv_actors()

    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    assert unreal.EditorLoadingAndSavingUtils.save_map(world, "/Game/Maps/Main")
    unreal.log("Saved /Game/Maps/Main with upright cottage, continuous fences, grounded props, and zero validation errors.")


if __name__ == "__main__":
    main()
