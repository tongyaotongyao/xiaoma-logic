"""使用 Blender 4.0 生成模块 3 的风格化蝴蝶（上下双翅带尾突 + 触角细身）与微卷花瓣/落叶 FBX 模型。"""

import math
from pathlib import Path
import bpy
import bmesh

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


def make_mat(name, rgba, roughness=0.55):
    mat = bpy.data.materials.new(name)
    mat.diffuse_color = rgba
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = rgba
        bsdf.inputs["Roughness"].default_value = roughness
    return mat


def export_fbx(obj, out_path: Path):
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
    bpy.ops.object.shade_smooth()
    poly_count = len(obj.data.polygons)
    vert_count = len(obj.data.vertices)
    bpy.ops.export_scene.fbx(
        filepath=str(out_path),
        use_selection=True,
        global_scale=1.0,
        apply_unit_scale=True,
        apply_scale_options="FBX_SCALE_ALL",
        use_mesh_modifiers=True,
        mesh_smooth_type="FACE",
        add_leaf_bones=False,
    )
    print(f"[M3-FBX] {out_path.name}: verts={vert_count}, polys={poly_count}")


def build_butterfly_wing_left():
    """构建左侧上下双翅剪影（+X 朝前，-Y 向左伸展，枢轴在 Y=0 身体连接处）。"""
    clear_scene()
    mat = make_mat("MI_ButterflyWing_Base", (1.0, 0.88, 0.42, 1.0), 0.45)

    # 轮廓点（逆时针，位于 XY 平面，+X 向前，-Y 向左展翅）
    # 前翅圆阔，后翅带精致尾突
    outline = [
        (0.06, 0.00, 0.00),   # 前翅根部
        (0.24, -0.14, 0.02),  # 前翅前缘中段
        (0.36, -0.34, 0.04),  # 前翅外上圆角
        (0.30, -0.50, 0.03),  # 前翅翼尖
        (0.14, -0.54, 0.02),  # 前翅外缘
        (0.02, -0.40, 0.01),  # 前后翅交界凹口
        (-0.04, -0.42, 0.01), # 后翅外上缘
        (-0.18, -0.36, 0.01), # 后翅外缘
        (-0.28, -0.24, 0.00), # 后翅尾突根外侧
        (-0.38, -0.28, -0.01),# 后翅精致尾突尖端
        (-0.34, -0.17, 0.00), # 尾突内侧
        (-0.24, -0.09, 0.00), # 后翅内缘
        (-0.10, 0.00, 0.00),  # 后翅根部
    ]

    mesh = bpy.data.meshes.new("ButterflyWingLMesh")
    obj = bpy.data.objects.new("ButterflyWingL", mesh)
    bpy.context.collection.objects.link(obj)

    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.new("UVMap")
    # 中心汇聚点，形成规整放射状面片便于细分平滑与 UV 渐变
    center_v = bm.verts.new((0.02, -0.20, 0.02))
    ring_verts = [bm.verts.new(pt) for pt in outline]
    n = len(ring_verts)
    for i in range(n):
        v1 = ring_verts[i]
        v2 = ring_verts[(i + 1) % n]
        f = bm.faces.new((center_v, v1, v2))
        for loop in f.loops:
            co = loop.vert.co
            # U: 0(翅根) -> 1(翅尖), V: 0(后翅) -> 1(前翅)
            u = min(1.0, max(0.0, -co.y / 0.56))
            v = min(1.0, max(0.0, (co.x + 0.38) / 0.76))
            loop[uv_layer].uv = (u, v)

    bm.to_mesh(mesh)
    bm.free()

    obj.data.materials.append(mat)
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)

    # 实体化极薄厚度 + 细分平滑，确保双面光影柔和无纸片穿帮
    sol = obj.modifiers.new("Solidify", "SOLIDIFY")
    sol.thickness = 0.012
    sol.offset = 0.0
    bpy.ops.object.modifier_apply(modifier=sol.name)

    sub = obj.modifiers.new("Subsurf", "SUBSURF")
    sub.levels = 2
    sub.render_levels = 2
    bpy.ops.object.modifier_apply(modifier=sub.name)

    export_fbx(obj, OUT_DIR / "ButterflyWingL.fbx")


def build_butterfly_body():
    """构建细长圆润蝶身与一对微弯触角（+X 朝前）。"""
    clear_scene()
    body_mat = make_mat("MI_Butterfly_Body", (0.24, 0.18, 0.15, 1.0), 0.55)
    parts = []

    # 细长躯干（胸+腹）
    bpy.ops.mesh.primitive_uv_sphere_add(segments=16, ring_count=10, radius=0.045, location=(0.0, 0.0, 0.0))
    torso = bpy.context.active_object
    torso.scale = (3.4, 0.72, 0.72)
    torso.data.materials.append(body_mat)
    parts.append(torso)

    # 小圆头
    bpy.ops.mesh.primitive_uv_sphere_add(segments=14, ring_count=10, radius=0.042, location=(0.15, 0.0, 0.01))
    head = bpy.context.active_object
    head.data.materials.append(body_mat)
    parts.append(head)

    # 一对微弯精致触角 + 触角尖小球
    for sy in (-1, 1):
        bpy.ops.mesh.primitive_cylinder_add(
            vertices=8, radius=0.008, depth=0.18,
            location=(0.24, sy * 0.055, 0.045),
            rotation=(sy * 0.25, math.pi * 0.36, sy * 0.42)
        )
        ant = bpy.context.active_object
        ant.data.materials.append(body_mat)
        parts.append(ant)

        bpy.ops.mesh.primitive_uv_sphere_add(segments=10, ring_count=8, radius=0.016, location=(0.31, sy * 0.095, 0.075))
        tip = bpy.context.active_object
        tip.data.materials.append(body_mat)
        parts.append(tip)

    bpy.ops.object.select_all(action="DESELECT")
    for p in parts:
        p.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.join()
    obj = bpy.context.active_object
    sub = obj.modifiers.new("Subsurf", "SUBSURF")
    sub.levels = 1
    sub.render_levels = 1
    bpy.ops.object.modifier_apply(modifier=sub.name)
    export_fbx(obj, OUT_DIR / "ButterflyBody.fbx")


def build_petal_3d():
    """构建带自然微卷弧度的风格化花瓣/落叶网格。"""
    clear_scene()
    mat = make_mat("MI_Petal_Base", (0.99, 0.80, 0.88, 1.0), 0.50)

    # 水滴形/花瓣形轮廓（带微凹顶口和柔和弧度）
    outline = [
        (-0.22, 0.00, 0.02),  # 瓣根
        (-0.10, -0.14, 0.00),
        (0.08, -0.16, 0.02),
        (0.22, -0.07, 0.05),
        (0.19, 0.00, 0.04),   # 顶口微凹
        (0.22, 0.07, 0.05),
        (0.08, 0.16, 0.02),
        (-0.10, 0.14, 0.00),
    ]

    mesh = bpy.data.meshes.new("Petal3DMesh")
    obj = bpy.data.objects.new("Petal3D", mesh)
    bpy.context.collection.objects.link(obj)

    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.new("UVMap")
    center_v = bm.verts.new((0.02, 0.0, -0.015))
    ring_verts = [bm.verts.new(pt) for pt in outline]
    n = len(ring_verts)
    for i in range(n):
        f = bm.faces.new((center_v, ring_verts[i], ring_verts[(i + 1) % n]))
        for loop in f.loops:
            co = loop.vert.co
            u = min(1.0, max(0.0, (co.x + 0.22) / 0.44))
            v = min(1.0, max(0.0, (co.y + 0.16) / 0.32))
            loop[uv_layer].uv = (u, v)
    bm.to_mesh(mesh)
    bm.free()

    obj.data.materials.append(mat)
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)

    sol = obj.modifiers.new("Solidify", "SOLIDIFY")
    sol.thickness = 0.012
    bpy.ops.object.modifier_apply(modifier=sol.name)

    sub = obj.modifiers.new("Subsurf", "SUBSURF")
    sub.levels = 2
    sub.render_levels = 2
    bpy.ops.object.modifier_apply(modifier=sub.name)

    export_fbx(obj, OUT_DIR / "Petal3D.fbx")


if __name__ == "__main__":
    build_butterfly_wing_left()
    build_butterfly_body()
    build_petal_3d()
    print("[M3-FBX] Butterfly & Petal meshes exported successfully.")
