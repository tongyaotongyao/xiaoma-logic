"""使用 Blender 4.0 生成模块 1 的风格化牧场障碍物与立体四叶草 FBX 模型。"""

import math
from pathlib import Path
import bpy
import bmesh
from mathutils import Vector, Euler

ROOT = Path(__file__).resolve().parents[1]
OUT_DIR = ROOT / "ImportSource" / "Props"
OUT_DIR.mkdir(parents=True, exist_ok=True)


def clear_scene():
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)
    for m in list(bpy.data.meshes):
        bpy.data.meshes.remove(m)
    for mat in list(bpy.data.materials):
        bpy.data.materials.remove(mat)


def make_mat(name, rgba, roughness=0.72):
    mat = bpy.data.materials.new(name)
    mat.diffuse_color = rgba
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = rgba
        bsdf.inputs["Roughness"].default_value = roughness
    return mat


def smooth_and_subsurf(obj, levels=1):
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    bpy.ops.object.shade_smooth()
    if levels > 0:
        mod = obj.modifiers.new(name="Subsurf", type="SUBSURF")
        mod.levels = levels
        mod.render_levels = levels
        bpy.ops.object.modifier_apply(modifier=mod.name)
    obj.select_set(False)


def join_and_export(parts, out_path: Path):
    bpy.ops.object.select_all(action="DESELECT")
    for p in parts:
        p.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.join()
    obj = bpy.context.active_object
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
    # 贴地归一化（底面 Z = 0，XY 居中）
    verts = [obj.matrix_world @ v.co for v in obj.data.vertices]
    min_x = min(v.x for v in verts)
    max_x = max(v.x for v in verts)
    min_y = min(v.y for v in verts)
    max_y = max(v.y for v in verts)
    min_z = min(v.z for v in verts)
    cx = (min_x + max_x) * 0.5
    cy = (min_y + max_y) * 0.5
    for v in obj.data.vertices:
        v.co.x -= cx
        v.co.y -= cy
        v.co.z -= min_z
    obj.data.update()
    bpy.ops.object.shade_smooth()

    poly_count = len(obj.data.polygons)
    vert_count = len(obj.data.vertices)
    bpy.ops.export_scene.fbx(
        filepath=str(out_path),
        use_selection=True,
        global_scale=100.0,
        apply_unit_scale=True,
        apply_scale_options="FBX_SCALE_ALL",
        use_mesh_modifiers=True,
        mesh_smooth_type="FACE",
        add_leaf_bones=False,
    )
    print(f"[M1-FBX] {out_path.name}: verts={vert_count}, polys={poly_count}")


def build_hay_bale():
    clear_scene()
    straw = make_mat("MI_Obs_Straw", (0.88, 0.72, 0.34, 1.0), 0.85)
    straw_inner = make_mat("MI_Obs_StrawInner", (0.76, 0.58, 0.24, 1.0), 0.88)
    rope = make_mat("MI_Obs_Rope", (0.45, 0.28, 0.14, 1.0), 0.80)

    parts = []
    # 主草卷（横放圆润圆柱）
    bpy.ops.mesh.primitive_cylinder_add(vertices=24, radius=0.34, depth=0.62, location=(0, 0, 0.33), rotation=(0, math.pi * 0.5, 0))
    body = bpy.context.active_object
    # 对两端做倒角让边缘圆润
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.bevel(offset=0.06, segments=4, affect="EDGES")
    bpy.ops.object.mode_set(mode="OBJECT")
    body.data.materials.append(straw)
    smooth_and_subsurf(body, 1)
    parts.append(body)

    # 两侧旋涡草心微凸
    for sx in (-0.31, 0.31):
        bpy.ops.mesh.primitive_uv_sphere_add(segments=18, ring_count=12, radius=0.22, location=(sx, 0, 0.33))
        cap = bpy.context.active_object
        cap.scale = (0.18, 0.95, 0.95)
        cap.data.materials.append(straw_inner)
        smooth_and_subsurf(cap, 1)
        parts.append(cap)

    # 两道捆绳
    for rx in (-0.16, 0.16):
        bpy.ops.mesh.primitive_torus_add(
            major_radius=0.345, minor_radius=0.024,
            major_segments=28, minor_segments=12,
            location=(rx, 0, 0.33), rotation=(0, math.pi * 0.5, 0)
        )
        r = bpy.context.active_object
        r.data.materials.append(rope)
        smooth_and_subsurf(r, 0)
        parts.append(r)

    join_and_export(parts, OUT_DIR / "ObsHayBale.fbx")


def build_wood_stump():
    clear_scene()
    bark = make_mat("MI_Obs_Bark", (0.48, 0.31, 0.18, 1.0), 0.82)
    wood_top = make_mat("MI_Obs_WoodTop", (0.86, 0.72, 0.50, 1.0), 0.72)
    leaf = make_mat("MI_Obs_Sprout", (0.34, 0.76, 0.32, 1.0), 0.55)

    parts = []
    # 圆润收腰木桩主体（底部微扩像树根）
    bpy.ops.mesh.primitive_cylinder_add(vertices=24, radius=0.31, depth=0.52, location=(0, 0, 0.26))
    stump = bpy.context.active_object
    for v in stump.data.vertices:
        z_norm = (v.co.z + 0.26) / 0.52  # 0..1
        ang = math.atan2(v.co.y, v.co.x)
        flare = 1.18 if z_norm < 0.25 else (0.94 + 0.08 * math.sin(z_norm * math.pi))
        ridge = 1.0 + 0.05 * math.sin(ang * 6.0) * (1.0 - 0.5 * z_norm)
        v.co.x *= flare * ridge
        v.co.y *= flare * ridge
    stump.data.update()
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.bevel(offset=0.035, segments=3, affect="EDGES")
    bpy.ops.object.mode_set(mode="OBJECT")
    stump.data.materials.append(bark)
    smooth_and_subsurf(stump, 1)
    parts.append(stump)

    # 浅色年轮顶盖
    bpy.ops.mesh.primitive_cylinder_add(vertices=24, radius=0.255, depth=0.035, location=(0, 0, 0.525))
    top = bpy.context.active_object
    top.data.materials.append(wood_top)
    smooth_and_subsurf(top, 1)
    parts.append(top)

    # 侧面两片萌芽小绿叶
    for side, ang_z, pitch in ((1, 0.5, 0.55), (-1, 0.85, 0.35)):
        bpy.ops.mesh.primitive_uv_sphere_add(segments=14, ring_count=10, radius=0.10, location=(0.30, side * 0.06, 0.24))
        lf = bpy.context.active_object
        lf.scale = (1.35, 0.65, 0.28)
        lf.rotation_euler = (pitch * side, -0.35, ang_z)
        lf.data.materials.append(leaf)
        smooth_and_subsurf(lf, 1)
        parts.append(lf)

    join_and_export(parts, OUT_DIR / "ObsWoodStump.fbx")


def build_moss_rock():
    clear_scene()
    stone = make_mat("MI_Obs_Stone", (0.68, 0.66, 0.61, 1.0), 0.78)
    stone_sub = make_mat("MI_Obs_StoneSub", (0.58, 0.56, 0.52, 1.0), 0.80)
    moss = make_mat("MI_Obs_Moss", (0.42, 0.76, 0.36, 1.0), 0.74)

    parts = []
    # 主圆润鹅卵石
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=3, radius=0.35, location=(-0.03, 0.02, 0.24))
    rock1 = bpy.context.active_object
    for v in rock1.data.vertices:
        n = 1.0 + 0.07 * math.sin(v.co.x * 7.0) * math.cos(v.co.y * 6.0)
        v.co.x *= 1.08 * n
        v.co.y *= 0.96 * n
        v.co.z *= 0.76 * n
        if v.co.z < -0.22:
            v.co.z = -0.22
    rock1.data.update()
    rock1.data.materials.append(stone)
    smooth_and_subsurf(rock1, 1)
    parts.append(rock1)

    # 旁侧小石头
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=3, radius=0.19, location=(0.24, -0.16, 0.14))
    rock2 = bpy.context.active_object
    rock2.scale = (1.1, 0.92, 0.78)
    rock2.data.materials.append(stone_sub)
    smooth_and_subsurf(rock2, 1)
    parts.append(rock2)

    # 顶部柔和卡通苔藓帽
    bpy.ops.mesh.primitive_uv_sphere_add(segments=20, ring_count=12, radius=0.26, location=(-0.04, 0.04, 0.41))
    cap = bpy.context.active_object
    cap.scale = (1.05, 0.92, 0.32)
    cap.data.materials.append(moss)
    smooth_and_subsurf(cap, 1)
    parts.append(cap)

    join_and_export(parts, OUT_DIR / "ObsMossRock.fbx")


def build_clover_3d():
    clear_scene()
    jade = make_mat("MI_Pickup_CloverJade", (0.18, 0.78, 0.36, 1.0), 0.36)
    stem_mat = make_mat("MI_Pickup_CloverStem", (0.14, 0.56, 0.24, 1.0), 0.48)

    parts = []
    # 四瓣饱满立体心形叶（每瓣由两颗交叠圆润水滴构成）
    for i in range(4):
        ang = i * (math.pi * 0.5) + math.pi * 0.25
        for side in (-1, 1):
            a = ang + side * 0.26
            dist = 0.20
            lx = math.cos(a) * dist
            ly = math.sin(a) * dist
            bpy.ops.mesh.primitive_uv_sphere_add(segments=18, ring_count=12, radius=0.135, location=(lx, ly, 0.16))
            lobe = bpy.context.active_object
            lobe.scale = (1.18, 0.90, 0.38)
            lobe.rotation_euler = (0.0, -0.18, a)
            lobe.data.materials.append(jade)
            smooth_and_subsurf(lobe, 1)
            parts.append(lobe)

    # 中心叶心
    bpy.ops.mesh.primitive_uv_sphere_add(segments=14, ring_count=10, radius=0.08, location=(0, 0, 0.145))
    center = bpy.context.active_object
    center.scale = (1.0, 1.0, 0.55)
    center.data.materials.append(stem_mat)
    smooth_and_subsurf(center, 1)
    parts.append(center)

    # 弯曲小叶柄
    bpy.ops.mesh.primitive_cylinder_add(vertices=12, radius=0.028, depth=0.18, location=(0.02, -0.02, 0.07), rotation=(0.22, 0.18, 0))
    stem = bpy.context.active_object
    stem.data.materials.append(stem_mat)
    smooth_and_subsurf(stem, 1)
    parts.append(stem)

    join_and_export(parts, OUT_DIR / "Clover3D.fbx")


if __name__ == "__main__":
    build_hay_bale()
    build_wood_stump()
    build_moss_rock()
    build_clover_3d()
    print("[M1-FBX] All 4 stylized props exported successfully.")
