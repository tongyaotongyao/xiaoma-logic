"""用 Quaternius Stylized Nature 资产替换主场景中的占位树/花，并布置棋盘外围自然环境。"""

import unreal


level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
assets = unreal.EditorAssetLibrary

assert level_editor.load_level("/Game/Maps/Main")

# 1. 清理旧的几何体占位树/花和上次生成的 QEnv_ 装饰（保证脚本幂等）
for actor in list(actors_sub.get_all_level_actors()):
    label = actor.get_actor_label()
    if label.startswith(("树干_", "树冠_", "树冠亮点_", "花丛_", "花心_", "QEnv_")):
        actors_sub.destroy_actor(actor)

GROUND_Z = -45.0  # 软草地顶面高度

mesh_cache = {}
def load_mesh(name):
    if name not in mesh_cache:
        m = assets.load_asset(f"/Game/Quaternius/Nature/{name}.{name}")
        assert m, f"Missing mesh: {name}"
        mesh_cache[name] = m
    return mesh_cache[name]


def spawn_env(label, mesh_name, x, y, yaw=0.0, scale=1.0, z_offset=0.0, cast_shadow=True):
    mesh = load_mesh(mesh_name)
    actor = actors_sub.spawn_actor_from_class(
        unreal.StaticMeshActor,
        unreal.Vector(x, y, GROUND_Z + z_offset),
        unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw),
    )
    actor.set_actor_label(f"QEnv_{label}")
    actor.set_actor_scale3d(unreal.Vector(scale, scale, scale))
    comp = actor.static_mesh_component
    comp.set_static_mesh(mesh)
    comp.set_cast_shadow(cast_shadow)
    comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    return actor


# 棋盘范围约为 x: [-56, 616], y: [-56, 616]（每格 112cm，共 6x6）
# 待命区约为 x: [-50, 610], y: [735, 895]
# 2. 外围森林与松树环绕（远景与两侧，不遮挡主相机俯视角）
trees = [
    ("Tree_L1", "CommonTree_1", -340, 120, 25, 0.58),
    ("Tree_L2", "Pine_1", -420, 480, 110, 0.62),
    ("Tree_L3", "CommonTree_2", -290, 820, -40, 0.55),
    ("Tree_L4", "Pine_2", -380, -240, 65, 0.60),
    ("Tree_R1", "CommonTree_3", 920, 160, 145, 0.55),
    ("Tree_R2", "Pine_2", 980, 540, -75, 0.62),
    ("Tree_R3", "CommonTree_1", 890, 860, 40, 0.56),
    ("Tree_R4", "Pine_1", 950, -220, 190, 0.58),
    ("Tree_B1", "CommonTree_2", -80, 1120, 15, 0.58),
    ("Tree_B2", "Pine_1", 280, 1180, 85, 0.65),
    ("Tree_B3", "CommonTree_3", 640, 1130, -55, 0.56),
    ("Tree_B4", "Pine_2", 1040, 1080, 130, 0.64),
    ("Tree_B5", "CommonTree_1", -480, 1060, 50, 0.62),
]
for item in trees:
    spawn_env(*item)

# 3. 棋盘外围中等灌木与自然石块过渡
bushes_rocks = [
    ("Bush_1", "Bush_Common_Flowers", -220, 280, 20, 0.72),
    ("Bush_2", "Bush_Common", -230, -40, 130, 0.65),
    ("Bush_3", "Bush_Common_Flowers", 780, 320, -60, 0.72),
    ("Bush_4", "Bush_Common", 810, -20, 45, 0.68),
    ("Bush_5", "Bush_Common_Flowers", 790, 720, 95, 0.70),
    ("Bush_6", "Bush_Common", -210, 690, -25, 0.68),
    ("Rock_1", "Rock_Medium_1", -250, 440, 35, 0.45),
    ("Rock_2", "Rock_Medium_2", 830, 490, 150, 0.45),
    ("Rock_3", "Rock_Medium_3", -160, 960, -80, 0.42),
    ("Rock_4", "Rock_Medium_1", 750, 960, 70, 0.40),
    ("Rock_5", "Rock_Medium_2", 120, -230, 15, 0.36),
    ("Rock_6", "Rock_Medium_3", 480, -240, 115, 0.38),
]
for item in bushes_rocks:
    spawn_env(*item)

# 4. 近景花丛、草簇、蕨类与蘑菇点缀（替换原有 6 个球形花丛，丰富桌面边缘）
details = [
    ("Flower_1", "Flower_3_Group", -145, -65, 15, 0.38, 0.0, True),
    ("Flower_2", "Flower_4_Group", 710, -45, 70, 0.35, 0.0, True),
    ("Flower_3", "Flower_3_Group", -150, 560, 135, 0.40, 0.0, True),
    ("Flower_4", "Flower_4_Group", 715, 580, -45, 0.36, 0.0, True),
    ("Flower_5", "Flower_3_Group", 35, -135, 90, 0.36, 0.0, True),
    ("Flower_6", "Flower_4_Group", 555, -140, 205, 0.34, 0.0, True),
    ("Grass_1", "Grass_Common_Short", -125, 130, 10, 0.45, 0.0, False),
    ("Grass_2", "Grass_Wispy_Short", -135, 340, 65, 0.42, 0.0, False),
    ("Grass_3", "Grass_Common_Short", 690, 150, 120, 0.45, 0.0, False),
    ("Grass_4", "Grass_Wispy_Short", 695, 390, -30, 0.42, 0.0, False),
    ("Grass_5", "Grass_Common_Short", 280, -135, 45, 0.40, 0.0, False),
    ("Grass_6", "Grass_Wispy_Short", -115, 780, 15, 0.42, 0.0, False),
    ("Grass_7", "Grass_Common_Short", 675, 810, 85, 0.42, 0.0, False),
    ("Fern_1", "Fern_1", -175, 220, 35, 0.35, 0.0, False),
    ("Fern_2", "Fern_1", 740, 240, 160, 0.35, 0.0, False),
    ("Mush_1", "Mushroom_Common", -185, 470, 20, 0.55, 0.0, True),
    ("Mush_2", "Mushroom_Common", 760, 450, 140, 0.55, 0.0, True),
    ("Pebble_1", "Pebble_Round_1", -120, 45, 30, 0.75, 0.0, False),
    ("Pebble_2", "Pebble_Round_2", 680, 60, 95, 0.75, 0.0, False),
    ("Path_1", "RockPath_Round_Small_1", 280, 665, 90, 0.55, 1.0, False),
    ("Path_2", "RockPath_Square_Small_1", 190, 665, 12, 0.55, 1.0, False),
    ("Path_3", "RockPath_Round_Small_1", 370, 665, 80, 0.55, 1.0, False),
]
for item in details:
    spawn_env(*item)

assert level_editor.save_current_level()
unreal.log("Q_SCENE: Main map dressed with Quaternius stylized nature")
